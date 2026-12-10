FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    cmake \
    curl \
    g++ \
    git \
    libbz2-dev \
    libcli11-dev \
    libfmt-dev \
    liblzma-dev \
    make \
    ninja-build \
    nlohmann-json3-dev \
    pkg-config \
    python3 \
    python3-matplotlib \
    python3-numpy \
    python3-pandas \
    python3-pip \
    tar \
    unzip \
    wget \
    xz-utils \
    zip \
    zlib1g-dev \
    && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /opt/champsim-deps/x64-linux/lib/manual-link /opt/champsim-deps/x64-linux/include \
    && ln -s /usr/include/CLI /opt/champsim-deps/x64-linux/include/CLI \
    && ln -s /usr/include/nlohmann /opt/champsim-deps/x64-linux/include/nlohmann \
    && ln -s /usr/include/fmt /opt/champsim-deps/x64-linux/include/fmt \
    && ln -s /usr/include/lzma.h /opt/champsim-deps/x64-linux/include/lzma.h \
    && ln -s /usr/include/lzma /opt/champsim-deps/x64-linux/include/lzma \
    && ln -s /usr/include/zlib.h /opt/champsim-deps/x64-linux/include/zlib.h \
    && ln -s /usr/include/zconf.h /opt/champsim-deps/x64-linux/include/zconf.h \
    && ln -s /usr/include/bzlib.h /opt/champsim-deps/x64-linux/include/bzlib.h \
    && ar rcs /opt/champsim-deps/x64-linux/lib/libCLI11.a

RUN git config --global --add safe.directory '*'

WORKDIR /workspace
