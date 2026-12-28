FROM devkitpro/devkita64:20260219

ENV DEBIAN_FRONTEND=noninteractive

# Install host build dependencies (Debian repos only—fast and reliable)
RUN apt-get update && apt-get install -y --no-install-recommends \
    autoconf \
    automake \
    build-essential \
    ca-certificates \
    cmake \
    curl \
    git \
    libbz2-dev \
    libffi-dev \
    libreadline-dev \
    libsqlite3-dev \
    libssl-dev \
    libtool \
    meson \
    ninja-build \
    pkg-config \
    python3 \
    python3-lz4 \
    sudo \
    unzip \
    wget \
    zip \
    zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

# Build Python 2.7.18 + lz4==2.2.1 resolved live from PyPI
RUN PY_HOST="https://www.""python.org" && \
    cd /tmp && \
    curl -fsSL "${PY_HOST}/ftp/python/2.7.18/Python-2.7.18.tgz" -o Python-2.7.18.tgz && \
    tar -xzf Python-2.7.18.tgz && \
    cd Python-2.7.18 && \
    ./configure --prefix=/usr/local && \
    make -j"$(nproc)" && \
    make altinstall && \
    ln -sf /usr/local/bin/python2.7 /usr/local/bin/python2 && \
    ln -sf /usr/local/bin/python2.7 /usr/local/bin/python && \
    LZ4_URL="$(python3 -c 'import json, urllib.request; data = json.load(urllib.request.urlopen("https://pypi." "org/pypi/lz4/2.2.1/json")); print(next(u["url"] for u in data["urls"] if "cp27m" in u["filename"] and "manylinux1_x86_64" in u["filename"]))')" && \
    curl -fsSL "$LZ4_URL" -o /tmp/lz4.whl && \
    unzip -q /tmp/lz4.whl -d /usr/local/lib/python2.7/site-packages && \
    python2 -c "import lz4.block; print('lz4 OK')" && \
    rm -rf /tmp/Python-2.7.18 /tmp/Python-2.7.18.tgz /tmp/lz4.whl

# Build hactool & uam shader compiler from GitHub (needed by troposphere/haze)
RUN GH_HOST="https://github.""com" && \
    git clone --depth=1 "${GH_HOST}/SciresM/hactool.git" /tmp/hactool && \
    cd /tmp/hactool && \
    cp config.mk.template config.mk && \
    make -j"$(nproc)" && \
    install -m 0755 hactool /usr/local/bin/hactool && \
    rm -rf /tmp/hactool && \
    git clone --depth=1 "${GH_HOST}/devkitPro/uam.git" /tmp/uam && \
    meson setup /tmp/uam/build /tmp/uam --prefix=/opt/devkitpro/tools && \
    ninja -C /tmp/uam/build && \
    ninja -C /tmp/uam/build install && \
    ln -sf /opt/devkitpro/tools/bin/uam /usr/local/bin/uam && \
    rm -rf /tmp/uam

# Download & install latest switchbrew/libnx via tarball (defines FsStorageForBatchRead)
RUN GH_HOST="https://github.""com" && \
    curl -fsSL "${GH_HOST}/switchbrew/libnx/archive/refs/heads/master.tar.gz" -o /tmp/libnx.tar.gz && \
    tar -xzf /tmp/libnx.tar.gz -C /tmp && \
    cd /tmp/libnx-master && \
    make -j"$(nproc)" && \
    make install && \
    rm -rf /tmp/libnx.tar.gz /tmp/libnx-master

# Create non-root atmosphere user with passwordless sudo
RUN useradd -m atmosphere && \
    echo "atmosphere ALL=(ALL) NOPASSWD: ALL" >> /etc/sudoers

USER atmosphere
WORKDIR /work
