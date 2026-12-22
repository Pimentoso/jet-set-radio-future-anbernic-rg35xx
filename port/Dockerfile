FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y ca-certificates curl gnupg python3 cmake ninja-build git build-essential libgles2-mesa-dev libegl-dev libgbm-dev libdrm-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxkbcommon-dev libasound2-dev libudev-dev xvfb xauth glslang-dev libspirv-cross-c-shared-dev && curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | gpg --dearmor -o /etc/apt/trusted.gpg.d/llvm.gpg && echo 'deb https://apt.llvm.org/jammy/ llvm-toolchain-jammy-20 main' >/etc/apt/sources.list.d/llvm.list && apt-get update && apt-get install -y clang-20 llvm-20 lld-20 libc++-20-dev libc++abi-20-dev
ENV PATH=/usr/lib/llvm-20/bin:$PATH
RUN apt-get install -y libxss-dev libxfixes-dev libxtst-dev libxrender-dev libxinerama-dev pkg-config cabextract
COPY tools/sdl3.py tools/fetch.py /src/tools/
WORKDIR /src
RUN cd tools && python3 -c 'import sdl3,fetch; fetch.headers(); sdl3.source(fetch.PORT / "build")' && cmake -S ../build/SDL3-* -B /tmp/sdl -GNinja -DCMAKE_BUILD_TYPE=Release -DSDL_TEST_LIBRARY=OFF -DSDL_KMSDRM=ON && cmake --build /tmp/sdl -j8 && cmake --install /tmp/sdl && ldconfig
RUN apt-get install -y libsdl2-dev
