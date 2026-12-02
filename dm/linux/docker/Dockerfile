# x86_64 上交叉编译 Linux ARM64 AppImage 的容器（Windows / macOS / 任何 Linux 都行，只要有 Docker）：Ubuntu 24.04 的 clang 18 + lld，
# ARM64 sysroot（Debian 12 的开发包，glibc 2.36）在建镜像时做好放在 /opt/sysroot。用法见 build.sh。
# Container for cross-compiling the Linux ARM64 AppImage on x86_64 (Windows / macOS / any Linux, as long as Docker is there): Ubuntu 24.04's clang 18 + lld,
# with the ARM64 sysroot (Debian 12 development packages, glibc 2.36) prepared at image build time in /opt/sysroot. See build.sh for usage.
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      clang lld llvm cmake make pkg-config python3 python3-pil squashfs-tools curl ca-certificates file xz-utils \
    && rm -rf /var/lib/apt/lists/*
COPY tools/make_sysroot.sh /usr/local/bin/make_sysroot.sh
RUN /usr/local/bin/make_sysroot.sh /opt/sysroot
ENV DM_ROOT=/work
WORKDIR /src
