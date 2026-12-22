#include "gpu.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sys/stat.h>

extern "C" {
int display_open();
void display_close();
void display_size(int *, int *);
void display_vsync(int);
int display_present();
}
extern "C" char *translate_shader(bool vertex, const char *input);
void HostDecodeBlock(DWORD, const uint8_t *, uint32_t *);
namespace gpu {
struct Texture {
    TextureDesc desc;
    GLenum type;
    GLuint id = 0;
};
struct Shader {
    Stage stage;
    std::string source;
    GLuint id = 0;
};
struct Geometry {
    GLuint vbo = 0, ibo = 0, array = 0;
    UINT stride, vertices, indices;
};

static void upload(Texture *t, const SubData *initial) {
    auto &d = t->desc;
    glGenTextures(1, &t->id);
    glBindTexture(t->type, t->id);
    glTexParameteri(t->type, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(t->type, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(t->type, GL_TEXTURE_MAX_LEVEL, d.generateMips ? 16 : d.levels-1);
    bool depth = d.format == FORMAT_DEPTH;
    if (initial) {
        glTexParameteri(t->type, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        glTexParameteri(t->type, GL_TEXTURE_SWIZZLE_B, GL_RED);
    }
    for (unsigned face=0; face<(d.kind==KIND_CUBE ? 6 : 1); ++face)
    for (unsigned l=0; l<d.levels; ++l) {
        unsigned w=std::max(1u,d.width>>l), h=std::max(1u,d.height>>l), n=std::max(1u,d.depth>>l);
        std::vector<uint32_t> pixels;
        const void *data = nullptr;
        if (initial) {
            auto &s = initial[face*d.levels+l];
            data = s.data;
            if (d.format>=FORMAT_BC1 && d.format<=FORMAT_BC3) {
                unsigned fmt = d.format==FORMAT_BC1 ? 12 : d.format==FORMAT_BC2 ? 14 : 15;
                pixels.resize(w*h*n);
                for (unsigned z=0; z<n; ++z)
                for (unsigned y=0; y<h; y+=4)
                for (unsigned x=0; x<w; x+=4) {
                    uint32_t block[16];
                    HostDecodeBlock(fmt, (const uint8_t*)data+z*s.slicePitch+(y/4)*s.rowPitch+(x/4)*(fmt==12?8:16), block);
                    for (unsigned i=0; i<4 && y+i<h; ++i)
                        std::copy_n(block+4*i,std::min(4u,w-x),pixels.data()+(z*h+y+i)*w+x);
                }
                data=pixels.data();
            } else glPixelStorei(GL_UNPACK_ROW_LENGTH, s.rowPitch/4);
        }
        if (d.kind==KIND_3D) glTexImage3D(t->type,l,GL_RGBA8,w,h,n,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
        else glTexImage2D(d.kind==KIND_CUBE ? GL_TEXTURE_CUBE_MAP_POSITIVE_X+face : t->type,l,
                depth ? GL_DEPTH24_STENCIL8 : GL_RGBA8,w,h,0,depth ? GL_DEPTH_STENCIL : GL_RGBA,
                depth ? GL_UNSIGNED_INT_24_8 : GL_UNSIGNED_BYTE,data);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    }
    if (d.generateMips) glGenerateMipmap(t->type);
}

class GLES final : public Device {
    GLuint fb[2], ubo[2], vao, samplers[4], active=0;
    Geometry stream{};
    std::map<std::pair<Shader*,Shader*>, GLuint> programs;
    unsigned enabled=0;
    GLuint bound[4]={};
    GLenum types[4]={};
    Sampler settings[4]={};
    bool configured[4]={};
    State previous{};
    bool stateKnown=false;
    float viewport[4]={};
    RECT scissor={};
    uint8_t stencilRef=0;
    float blendFactor[4]={};
    const unsigned char *uniforms=nullptr;
    void constants(int i, unsigned size, const void *data) {
        if(size) glBindBufferRange(GL_UNIFORM_BUFFER,i,ubo[0],
            static_cast<const unsigned char*>(data)-uniforms,size);
    }
public:
    GLint alignment=0;
    void uploadUniforms(const std::vector<unsigned char>& bytes) {
        if(bytes.empty()) return;
        uniforms=bytes.data();
        glBindBuffer(GL_UNIFORM_BUFFER,ubo[0]);
        glBufferData(GL_UNIFORM_BUFFER,bytes.size(),uniforms,GL_STREAM_DRAW);
    }
private:
    std::map<std::pair<GLuint,GLuint>, GLuint> targets;
    GLuint current=0, colour=0, depth=0;
    void target(Texture *c, Texture *d) {
        GLuint next=c?c->id:0, z=d?d->id:0;
        if(current && colour==next && depth==z) return;
        auto &id=targets[{next,z}];
        bool fresh=!id;
        if(fresh) glGenFramebuffers(1,&id);
        glBindFramebuffer(GL_FRAMEBUFFER,id);
        current=id;
        colour=next;
        depth=z;
        if(fresh) {
            if(next) glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,next,0);
            if(z) glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_TEXTURE_2D,z,0);
        }
    }
    void blit(Texture *to, Texture *from, int w, int h) {
        target(from,nullptr);
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,to?fb[1]:0);
        current=0;
        if (to) glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,to->id,0);
        glBlitFramebuffer(0,0,from->desc.width,from->desc.height,0,to?0:h,w,to?h:0,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    }
    GLuint compile(Shader *s) {
        if (s->id) return s->id;
        GLuint id=glCreateShader(s->stage==STAGE_VERTEX ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        const char *text=s->source.c_str();
        glShaderSource(id,1,&text,nullptr);
        glCompileShader(id);
        GLint ok;
        glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if (!ok) {
            char log[2048];
            glGetShaderInfoLog(id,sizeof log,nullptr,log);
            fprintf(stderr,"GLSL %s\n",log);
            glDeleteShader(id);
            return 0;
        }
        return s->id=id;
    }
    GLuint program(Shader *v, Shader *p) {
        auto [it, inserted]=programs.emplace(std::make_pair(v,p),0);
        if (!inserted) return it->second;
        // A cold link can stall the renderer for tens of milliseconds on Mali.
        // Match the exact translated sources and driver before reusing a binary.
        uint64_t key=14695981039346656037ull;
        auto mix=[&](const char *str) {
            do { key=(key^(unsigned char)*str)*1099511628211ull; } while(*str++);
        };
        mix((const char*)glGetString(GL_RENDERER));
        mix((const char*)glGetString(GL_VERSION));
        mix(v->source.c_str());
        mix(p->source.c_str());
        const auto path="shaders/gl-"+std::to_string(key);
        GLuint id=glCreateProgram();
        GLint ok=0;
        GLenum format=0;
        std::ifstream cache(path,std::ios::binary|std::ios::ate);
        if(cache && cache.tellg()>4 && cache.tellg()<4194304) {
            std::vector<char> binary((size_t)cache.tellg()-sizeof format);
            cache.seekg(0);
            if(cache.read((char*)&format,sizeof format) && cache.read(binary.data(),binary.size())) {
                glProgramBinary(id,format,binary.data(),binary.size());
                glGetProgramiv(id,GL_LINK_STATUS,&ok);
            }
        }
        if(!ok) {
            if (!compile(v) || !compile(p)) {glDeleteProgram(id);return 0;}
            glAttachShader(id,v->id);
            glAttachShader(id,p->id);
            glProgramParameteri(id,GL_PROGRAM_BINARY_RETRIEVABLE_HINT,GL_TRUE);
            glLinkProgram(id);
            glGetProgramiv(id,GL_LINK_STATUS,&ok);
            if (!ok) {
                char log[2048];
                glGetProgramInfoLog(id,sizeof log,nullptr,log);
                fprintf(stderr,"GL link %s\n",log);
                glDeleteProgram(id);
                return 0;
            }
            GLint length=0;
            glGetProgramiv(id,GL_PROGRAM_BINARY_LENGTH,&length);
            if(length>0 && length<4194304) {
                std::vector<char> binary(length);
                GLsizei actual=0;
                glGetProgramBinary(id,length,&actual,&format,binary.data());
                if(actual>0) {
                    std::ofstream out(path+".tmp",std::ios::binary);
                    out.write((char*)&format,sizeof format);
                    out.write(binary.data(),actual);
                    out.close();
                    if(out) rename((path+".tmp").c_str(),path.c_str());
                }
            }
        }
        glUseProgram(active=id);
        for (int i=0; i<2; ++i) {
            GLuint block=glGetUniformBlockIndex(id,i?"PixelConstants":"VertexConstants");
            if (block!=GL_INVALID_INDEX) glUniformBlockBinding(id,block,i);
        }
        for (int i=0;i<4;i++) glUniform1i(glGetUniformLocation(id,("tex_"+std::to_string(i)).c_str()),i);
        return it->second=id;
    }
    static void buffers(Geometry &g,const float *v,UINT stride,UINT count,const uint32_t *idx,UINT length,GLenum usage) {
        g.stride=stride; g.vertices=count; g.indices=length;
        glBindBuffer(GL_ARRAY_BUFFER,g.vbo);
        if (v) glBufferData(GL_ARRAY_BUFFER,stride*count,v,usage);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,g.ibo);
        if (idx) glBufferData(GL_ELEMENT_ARRAY_BUFFER,length*4,idx,usage);
    }
public:
    GLES() {
        glGenFramebuffers(2,fb);
        glGenVertexArrays(1,&vao);
        glBindVertexArray(vao);
        glGenBuffers(1,ubo);
        glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT,&alignment);
        glGenBuffers(1,&stream.vbo);
        glGenBuffers(1,&stream.ibo);
        glGenSamplers(4,samplers);
        for (int i=0;i<4;i++) glBindSampler(i,samplers[i]);
        glFrontFace(GL_CCW);
        SetVSync(false);
    }
    ~GLES() override { display_close(); }
    const char *Name() override {return "OpenGL ES 3";}
    Texture *CreateTexture(const TextureDesc &d,const SubData *s) override {
        auto *t=new Texture{d, GLenum(d.kind==KIND_3D?GL_TEXTURE_3D:d.kind==KIND_CUBE?GL_TEXTURE_CUBE_MAP:GL_TEXTURE_2D)};
        glActiveTexture(GL_TEXTURE0);
        upload(t,s);
        glBindTexture(t->type,0);
        if (bound[0]) glBindTexture(types[0],bound[0]);
        return t;
    }
    void Release(Texture *t) override {
        if (!t) return;
        if (t->desc.target) {
            for(auto it=targets.begin(); it!=targets.end();) {
                if(it->first.first!=t->id && it->first.second!=t->id) {++it;continue;}
                if(it->second==current) current=0;
                glDeleteFramebuffers(1,&it->second);
                it=targets.erase(it);
            }
        }
        for (auto &id:bound) if (id==t->id) id=0;
        glDeleteTextures(1,&t->id);
        delete t;
    }
    void ClearBoth(Texture *c, Texture *d, const float rgba[4],bool z,bool stencil,float value,uint8_t s) {
        target(c,d);
        stateKnown=false;
        glDisable(GL_SCISSOR_TEST);
        glColorMask(1,1,1,1);
        glDepthMask(1); glStencilMask(255);
        glClearColor(rgba[0],rgba[1],rgba[2],rgba[3]);
        glClearDepthf(value); glClearStencil(s);
        glClear(GL_COLOR_BUFFER_BIT|(z?GL_DEPTH_BUFFER_BIT:0)|(stencil?GL_STENCIL_BUFFER_BIT:0));
    }
    void ClearColour(Texture *t,const float rgba[4],const RECT *rects,UINT count) override {
        target(t,nullptr);
        stateKnown=false;
        glColorMask(1,1,1,1);
        glClearColor(rgba[0],rgba[1],rgba[2],rgba[3]);
        scissor={};
        if (!rects || !count) {glDisable(GL_SCISSOR_TEST); glClear(GL_COLOR_BUFFER_BIT);return;}
        glEnable(GL_SCISSOR_TEST);
        for (unsigned i=0;i<count;i++) {
            auto &r=rects[i];
            if(memcmp(&scissor,&r,sizeof r)) {
        scissor=r;
        glScissor(r.left,r.top,r.right-r.left,r.bottom-r.top);
    }
            glClear(GL_COLOR_BUFFER_BIT);
        }
    }
    void ClearDepth(Texture *t,bool z,bool stencil,float value,uint8_t s) override {
        target(nullptr,t);
        glDisable(GL_SCISSOR_TEST);
        stateKnown=false;
        glDepthMask(1); glStencilMask(255);
        glClearDepthf(value); glClearStencil(s);
        glClear((z?GL_DEPTH_BUFFER_BIT:0)|(stencil?GL_STENCIL_BUFFER_BIT:0));
    }
    void Copy(Texture *to,Texture *from) override {blit(to,from,to->desc.width,to->desc.height);}
    bool Read(Texture *t,std::vector<uint8_t>&pixels,UINT &w,UINT &h) override {
        target(t,nullptr);
        w=t->desc.width; h=t->desc.height;
        pixels.resize(w*h*4);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        for (size_t i=0;i<pixels.size();i+=4) std::swap(pixels[i],pixels[i+2]);
        return glGetError()==GL_NO_ERROR;
    }
    bool ShaderCached(Stage,const std::string&) override {return true;}
    Shader *CreateShader(Stage stage,const std::string &source,uint16_t) override {
        // Translation is expensive on the A53. Cache only GLSL generated from this exact input.
        static const int created=mkdir("shaders",0700);
        uint64_t hash=14695981039346656037ull;
        for (unsigned char c:source) hash=(hash^c)*1099511628211ull;
        std::string path=std::string(stage==STAGE_VERTEX ? "shaders/es1-" : "shaders/es2-")+std::to_string(stage)+"-"+std::to_string(hash);
        std::ifstream cache(path,std::ios::binary|std::ios::ate);
        if (cache && cache.tellg()>0 && cache.tellg()<1048576) {
            std::string text((size_t)cache.tellg(),0);
            cache.seekg(0);
            if (cache.read(text.data(),text.size())) return new Shader{stage,std::move(text)};
        }
        char *translated=translate_shader(stage==STAGE_VERTEX,source.c_str());
        if (!translated) return nullptr;
        auto *s=new Shader{stage,translated};
        free(translated);
        std::ofstream out(path+".tmp",std::ios::binary);
        out << s->source;
        out.close();
        if (out) rename((path+".tmp").c_str(),path.c_str());
        return s;
    }
    Geometry *CreateGeometry(const float *v,UINT stride,UINT n,const uint32_t *i,UINT m) override {
        Geometry *g=new Geometry;
        glGenBuffers(1,&g->vbo); glGenBuffers(1,&g->ibo);
        glGenVertexArrays(1,&g->array);
        glBindVertexArray(g->array);
        buffers(*g,v,stride,n,i,m,GL_STATIC_DRAW);
        for(unsigned j=0;j<stride/16;++j) {
            glEnableVertexAttribArray(j);
            glVertexAttribPointer(j,4,GL_FLOAT,GL_FALSE,stride,(void*)(uintptr_t)(j*16));
        }
        return g;
    }
    void Release(Geometry *g) override {
        if (!g) return;
        glDeleteVertexArrays(1,&g->array); glDeleteBuffers(1,&g->vbo); glDeleteBuffers(1,&g->ibo); delete g;
    }
    UINT Samples(UINT) override {return 1;}
    void EndFrame(Texture *t,UINT,UINT) override {
        int w,h;
        display_size(&w,&h);
        blit(nullptr,t,w,h);
    }
    void Present() override {
        if (!display_present()) {
            SDL_Event event{};
            event.type=SDL_EVENT_QUIT;
            SDL_PushEvent(&event);
        }
    }
    void SetVSync(bool on) override {display_vsync(on?1:0);}
    void Resize(UINT,UINT) override {}
    void Submit(const Draw &d) override;
};
static void toggle(GLenum cap,bool on) { if (on) glEnable(cap); else glDisable(cap); }
void GLES::Submit(const Draw &d) {
    if (!d.vertexShader || !d.pixelShader) return;
    GLuint id=program(d.vertexShader,d.pixelShader);
    if (!id) return;
    if (active!=id) glUseProgram(active=id);
    target(d.colour,d.depth);
    auto &v=d.viewport;
    if(memcmp(viewport,v,sizeof viewport)) {
        memcpy(viewport,v,sizeof viewport);
        glViewport(v[0],v[1],v[2],v[3]);
    }
    glEnable(GL_SCISSOR_TEST);
    auto &r=d.scissor;
    if(memcmp(&scissor,&r,sizeof r)) {
        scissor=r;
        glScissor(r.left,r.top,r.right-r.left,r.bottom-r.top);
    }
    auto &s=d.state;
    if (!stateKnown || memcmp(&previous,&s,sizeof s) || stencilRef!=d.stencilRef ||
        (s.blendEnable && memcmp(blendFactor,d.blendFactor,sizeof blendFactor))) {
        previous=s;
        stencilRef=d.stencilRef;
        memcpy(blendFactor,d.blendFactor,sizeof blendFactor);
        stateKnown=true;
        glColorMask(s.writeMask&1,s.writeMask&2,s.writeMask&4,s.writeMask&8);
        toggle(GL_DEPTH_TEST,s.depthEnable);
        glDepthMask(s.depthWrite);
        glDepthFunc(GL_NEVER+s.depthFunc);
        toggle(GL_POLYGON_OFFSET_FILL,s.depthBias!=0);
        if (s.depthBias) glPolygonOffset(0,s.depthBias);
        toggle(GL_CULL_FACE,s.cull!=CULL_NONE);
        if (s.cull) glCullFace(s.cull==CULL_FRONT?GL_FRONT:GL_BACK);
        toggle(GL_STENCIL_TEST,s.stencilEnable);
        if (s.stencilEnable) {
            static const GLenum ops[]={GL_KEEP,GL_ZERO,GL_REPLACE,GL_INCR,GL_DECR,GL_INVERT,GL_INCR_WRAP,GL_DECR_WRAP};
            glStencilMask(s.stencilWrite);
            glStencilFunc(GL_NEVER+s.stencilFunc,d.stencilRef,s.stencilRead);
            glStencilOp(ops[s.stencilFail],ops[s.stencilDepthFail],ops[s.stencilPass]);
        }
        toggle(GL_BLEND,s.blendEnable);
        if (s.blendEnable) {
            static const GLenum factors[]={GL_ZERO,GL_ONE,GL_SRC_COLOR,GL_ONE_MINUS_SRC_COLOR,GL_SRC_ALPHA,
                GL_ONE_MINUS_SRC_ALPHA,GL_DST_ALPHA,GL_ONE_MINUS_DST_ALPHA,GL_DST_COLOR,GL_ONE_MINUS_DST_COLOR,
                GL_SRC_ALPHA_SATURATE,GL_CONSTANT_COLOR,GL_ONE_MINUS_CONSTANT_COLOR};
            static const GLenum ops[]={GL_FUNC_ADD,GL_FUNC_SUBTRACT,GL_FUNC_REVERSE_SUBTRACT,GL_MIN,GL_MAX};
            glBlendEquation(ops[s.blendOp]);
            glBlendFuncSeparate(factors[s.srcColour],factors[s.dstColour],factors[s.srcAlpha],factors[s.dstAlpha]);
            auto b=d.blendFactor;
            glBlendColor(b[0],b[1],b[2],b[3]);
        }
    }
    for (int i=0;i<4;i++) {
        auto *t=d.textures[i];
        if (bound[i]!=(t?t->id:0)) {
            glActiveTexture(GL_TEXTURE0+i);
            if (bound[i] && (!t || types[i]!=t->type)) glBindTexture(types[i],0);
            bound[i]=t?t->id:0;
            if (t) glBindTexture(types[i]=t->type,t->id);
        }
        if (!t) continue;
        auto a=d.samplers[i];
        if (t->desc.levels==1 && !t->desc.generateMips) a.maxLod=0;
        if (configured[i] && !memcmp(&settings[i],&a,sizeof a)) continue;
        settings[i]=a;
        configured[i]=true;
        GLuint unit=samplers[i];
        static const GLenum addr[]={GL_REPEAT,GL_MIRRORED_REPEAT,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
        glSamplerParameteri(unit,GL_TEXTURE_WRAP_S,addr[a.address[0]]);
        glSamplerParameteri(unit,GL_TEXTURE_WRAP_T,addr[a.address[1]]);
        glSamplerParameteri(unit,GL_TEXTURE_WRAP_R,addr[a.address[2]]);
        glSamplerParameteri(unit,GL_TEXTURE_MAG_FILTER,a.magLinear?GL_LINEAR:GL_NEAREST);
        GLenum filter=a.minLinear?GL_LINEAR:GL_NEAREST;
        if (a.maxLod>0 && (t->desc.levels>1 || t->desc.generateMips))
            filter=(a.mipLinear?GL_NEAREST_MIPMAP_LINEAR:GL_NEAREST_MIPMAP_NEAREST)+!!a.minLinear;
        glSamplerParameteri(unit,GL_TEXTURE_MIN_FILTER,filter);
        glSamplerParameterf(unit,GL_TEXTURE_MAX_LOD,a.maxLod);
    }
    constants(0,d.vertexConstantBytes,d.vertexConstants);
    constants(1,d.pixelConstantBytes,d.pixelConstants);
    auto &g=d.geometry?*d.geometry:stream;
    glBindVertexArray(d.geometry?g.array:vao);
    if (!d.geometry) {
        buffers(g,d.vertices,d.stride,d.vertexCount,d.indices,d.indexCount,GL_STREAM_DRAW);
        unsigned count=g.stride/16;
        while (enabled>count) glDisableVertexAttribArray(--enabled);
        while (enabled<count) glEnableVertexAttribArray(enabled++);
        for (unsigned i=0;i<count;i++) glVertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,g.stride,(void*)(uintptr_t)(i*16));
    }
    static const GLenum modes[]={GL_POINTS,GL_LINES,GL_LINE_STRIP,GL_TRIANGLES,GL_TRIANGLE_STRIP};
    if (g.indices && g.vertices) glDrawRangeElements(modes[s.topology],0,g.vertices-1,g.indices,GL_UNSIGNED_INT,nullptr);
    else if (g.indices) glDrawElements(modes[s.topology],g.indices,GL_UNSIGNED_INT,nullptr);
    else glDrawArrays(modes[s.topology],0,g.vertices);
}

// Two reusable command buffers. Only the worker touches GL. All transient
// draw inputs are copied before Jet2 can reuse them. Resource creation and
// readback drain the queue, while releases stay ordered with their draws.
class RenderWorker final : public Device {
    struct Cmd {
        enum Op { DrawOp, Colour, Both, Depth, CopyOp, DropTexture, DropGeometry, End, Swap } op;
        Draw d{};
        size_t vc=0, pc=0, vertices=0, indices=0;
        Cmd(Op op):op(op){}
    };
    struct Batch {
        std::vector<Cmd> jobs;
        std::vector<unsigned char> data;
        size_t last[2]={SIZE_MAX,SIZE_MAX};
        size_t lengths[2]={};
        size_t constant(int i,const void *src,size_t bytes,size_t alignment) {
            if(!src || !bytes) return SIZE_MAX;
            if(last[i]!=SIZE_MAX && lengths[i]==bytes && !memcmp(data.data()+last[i],src,bytes))
                return last[i];
            lengths[i]=bytes;
            return last[i]=copy(src,bytes,alignment);
        }
        size_t copy(const void *src,size_t bytes,size_t alignment=16) {
            if (!src || !bytes) return SIZE_MAX;
            size_t pos=(data.size()+alignment-1)&~(alignment-1);
            data.resize(pos);
            auto first=static_cast<const unsigned char*>(src);
            data.insert(data.end(),first,first+bytes);
            return pos;
        }
        void run(GLES &gpu) {
            gpu.uploadUniforms(data);
            auto ptr=[&](size_t pos)->void* {return pos==SIZE_MAX?nullptr:data.data()+pos;};
            for(auto &c:jobs) {
                auto &d=c.d;
                switch(c.op) {
                case Cmd::DrawOp:
                    d.vertexConstants=ptr(c.vc);
                    d.pixelConstants=ptr(c.pc);
                    d.vertices=(float*)ptr(c.vertices);
                    d.indices=(uint32_t*)ptr(c.indices);
                    gpu.Submit(d);
                    break;
                case Cmd::Colour: gpu.ClearColour(d.colour,d.blendFactor,(RECT*)ptr(c.vc),d.vertexCount); break;
                case Cmd::Both: gpu.ClearBoth(d.colour,d.depth,d.blendFactor,d.state.depthEnable,d.state.stencilEnable,d.viewport[0],d.stencilRef); break;
                case Cmd::Depth: gpu.ClearDepth(d.depth,d.state.depthEnable,d.state.stencilEnable,d.viewport[0],d.stencilRef); break;
                case Cmd::CopyOp: gpu.Copy(d.colour,d.textures[0]); break;
                case Cmd::DropTexture: gpu.Release(d.colour); break;
                case Cmd::DropGeometry: gpu.Release(d.geometry); break;
                case Cmd::End: gpu.EndFrame(d.colour,0,0); break;
                case Cmd::Swap: gpu.Present(); break;
                }
            }
            jobs.clear();
            data.clear();
            last[0]=last[1]=SIZE_MAX;
        }
    } record, queued;
    std::mutex lock;
    std::condition_variable wake, done;
    bool busy=false, finish=false;
    GLES *gpu=nullptr;
    std::function<void()> sync;
    std::thread worker;
    void loop() {
        std::unique_lock<std::mutex> guard(lock);
        for (;;) {
            wake.wait(guard,[&]{return busy||finish;});
            if(finish) break;
            guard.unlock();
            if(!queued.jobs.empty()) queued.run(*gpu);
            if(sync) sync();
            guard.lock();
            sync={};
            busy=false;
            done.notify_one();
        }
        delete gpu;
    }
    void flush(std::function<void()> action={}) {
        std::unique_lock<std::mutex> guard(lock);
        done.wait(guard,[&]{return !busy;});
        std::swap(queued,record);
        busy=true;
        bool wait=bool(action);
        sync=std::move(action);
        wake.notify_one();
        if(wait) done.wait(guard,[&]{return !busy;});
    }
public:
    RenderWorker():worker([this]{loop();}) {
        flush([&]{if(display_open()) gpu=new GLES;});
    }
    bool ready() const {return gpu!=nullptr;}
    ~RenderWorker() override {
        flush([]{});
        { std::lock_guard<std::mutex> guard(lock); finish=true; }
        wake.notify_one();
        worker.join();
    }
    const char *Name() override {return "OpenGL ES 3 worker";}
    UINT Samples(UINT) override {return 1;}
    void SetVSync(bool on) override {flush([&]{gpu->SetVSync(on);});}
    void Resize(UINT,UINT) override {}
    Texture *CreateTexture(const TextureDesc &d,const SubData *s) override {
        Texture *t=nullptr;
        flush([&]{t=gpu->CreateTexture(d,s);});
        return t;
    }
    void Release(Texture *t) override {
        if(t) record.jobs.emplace_back(Cmd::DropTexture).d.colour=t;
    }
    void Release(Geometry *g) override {
        if(g) record.jobs.emplace_back(Cmd::DropGeometry).d.geometry=g;
    }
    void ClearColour(Texture *t,const float *rgba,const RECT *rects,UINT count) override {
        auto &c=record.jobs.emplace_back(Cmd::Colour);
        c.d.colour=t;
        memcpy(c.d.blendFactor,rgba,16);
        c.vc=record.copy(rects,count*sizeof(RECT));
        c.d.vertexCount=count;
    }
    void ClearDepth(Texture *t,bool z,bool stencil,float value,uint8_t s) override {
        bool pair=!record.jobs.empty() && record.jobs.back().op==Cmd::Colour && !record.jobs.back().d.vertexCount;
        if(!pair) record.jobs.emplace_back(Cmd::Depth);
        else record.jobs.back().op=Cmd::Both;
        auto &d=record.jobs.back().d;
        d.depth=t; d.state.depthEnable=z; d.state.stencilEnable=stencil;
        d.viewport[0]=value; d.stencilRef=s;
    }
    void Copy(Texture *to,Texture *from) override {
        auto &d=record.jobs.emplace_back(Cmd::CopyOp).d;
        d.colour=to; d.textures[0]=from;
    }
    bool Read(Texture *t,std::vector<uint8_t>&pixels,UINT &w,UINT &h) override {
        bool ok=false;
        flush([&]{ok=gpu->Read(t,pixels,w,h);});
        return ok;
    }
    Shader *CreateShader(Stage s,const std::string &text,uint16_t mask) override {
        return gpu->CreateShader(s,text,mask);
    }
    bool ShaderCached(Stage,const std::string&) override {return true;}
    Geometry *CreateGeometry(const float *v,UINT stride,UINT n,const uint32_t *i,UINT m) override {
        Geometry *g=nullptr;
        flush([&]{g=gpu->CreateGeometry(v,stride,n,i,m);});
        return g;
    }
    void Submit(const Draw &d) override {
        auto &c=record.jobs.emplace_back(Cmd::DrawOp);
        c.d=d;
        c.vc=record.constant(0,d.vertexConstants,d.vertexConstantBytes,gpu->alignment);
        c.pc=record.constant(1,d.pixelConstants,d.pixelConstantBytes,gpu->alignment);
        c.vertices=record.copy(d.vertices,d.stride*d.vertexCount);
        c.indices=record.copy(d.indices,4*d.indexCount);
    }
    void EndFrame(Texture *t,UINT,UINT) override {record.jobs.emplace_back(Cmd::End).d.colour=t;}
    void Present() override {record.jobs.emplace_back(Cmd::Swap); flush();}
};

Device *CreateGLES(SDL_Window *, UINT, UINT) {
    auto *w=new RenderWorker;
    if(w->ready()) return w;
    delete w;
    return nullptr;
}
}
