"""Limit bandwidth spent checking unmodified game assets on the H700."""
from pathlib import Path


def apply(root):
    p = root / 'textures.cpp'
    s = p.read_text()
    s = s.replace('unsigned used = 0;', '''unsigned used = 0;
    uint64_t probe = 0;
    unsigned dynamicUntil = 0;''')
    s = s.replace('entry.checked = s_frame;', '''bool continuous = entry.checked + 1 == s_frame && entry.checked != 0;
        entry.checked = s_frame;''')
    s = s.replace('uint64_t hash = Hash(data, bytes, info.format);', '''// Registration, lock and copy call HostTextureTouched. Recheck all
            // bytes on those paths, on reappearance, and for dynamic textures.
            // For stable large resources also sample every frame and stagger
            // full checks to catch writes bypassing the Xbox API.
            uint64_t probe = 0;
            if (bytes >= 4096) {
                for (unsigned j = 0; j < 8; ++j) {
                    uint64_t word;
                    memcpy(&word, data + (size_t)(bytes - 8) * j / 7, 8);
                    probe = (probe ^ word) * 1099511628211ull;
                }
            }
            bool full = !continuous || !entry.texture || bytes < 4096 ||
                        entry.probe != probe || s_frame < entry.dynamicUntil ||
                        ((s_frame + ((texture->Data >> 8) ^ (texture->Data >> 16))) & 15) == 0;
            uint64_t hash = full ? Hash(data, bytes, info.format) : entry.hash;
            entry.probe = probe;
            if (continuous && entry.texture && hash != entry.hash) entry.dynamicUntil = s_frame + 120;''')
    assert 'entry.dynamicUntil' in s
    p.write_text(s)
    p = root / 'device.cpp'
    s = p.read_text().replace('GeometryEntry & e = s_geometry[key];\n\te.frame = s_drawFrame;', '''GeometryEntry & e = s_geometry[key];
    bool continuous = e.frame + 1 == s_drawFrame || e.frame == s_drawFrame;
    e.frame = s_drawFrame;''')
    s = s.replace('if (!indexWritten || !vertexWritten || indexWritten != e.indexWritten || vertexWritten != e.vertexWritten || sample != e.sample) {', '''// Cached static meshes recur in consecutive frames. Always verify
    // previously changing meshes and periodically revalidate the whole buffer.
    bool audit = ((s_drawFrame + (buffer->Data >> 6) + count) & 15) == 0;
    if (!continuous || e.changes || audit || indexWritten != e.indexWritten || vertexWritten != e.vertexWritten || sample != e.sample) {''')
    assert 'bool audit =' in s
    p.write_text(s)
