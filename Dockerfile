FROM devkitpro/devkita64:20260219

ENV DEBIAN_FRONTEND=noninteractive

# Install host build dependencies (no python2 apt package on Debian 12+)
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    curl \
    git \
    libbz2-dev \
    libffi-dev \
    libreadline-dev \
    libsqlite3-dev \
    libssl-dev \
    python3 \
    python3-lz4 \
    sudo \
    unzip \
    wget \
    zip \
    zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

# Build Python 2.7.18 from source and install lz4==2.2.1 wheel directly (matches upstream Dockerfile)
RUN PY_HOST="https://www.""python.org" && \
    WHL_HOST="https://files.""pythonhosted.org" && \
    cd /tmp && \
    curl -fsSL "${PY_HOST}/ftp/python/2.7.18/Python-2.7.18.tgz" -o Python-2.7.18.tgz && \
    tar -xzf Python-2.7.18.tgz && \
    cd Python-2.7.18 && \
    ./configure --prefix=/usr/local && \
    make -j"$(nproc)" && \
    make altinstall && \
    ln -sf /usr/local/bin/python2.7 /usr/local/bin/python2 && \
    ln -sf /usr/local/bin/python2.7 /usr/local/bin/python && \
    curl -fsSL "${WHL_HOST}/packages/82/3e/34c694df4656e750770cc2fa166ad2dbbe19dc28228e2337f0dd8f7c4f78/lz4-2.2.1-cp27-cp27m-manylinux1_x86_64.whl" -o /tmp/lz4.whl && \
    unzip -q /tmp/lz4.whl -d /usr/local/lib/python2.7/site-packages && \
    python2 -c "import lz4.block; print('lz4 OK')" && \
    rm -rf /tmp/Python-2.7.18 /tmp/Python-2.7.18.tgz /tmp/lz4.whl

# Update package database first (-Syu), then install tools & portlibs for N-OS + NOS-Toolbox
RUN dkp-pacman -Syu --noconfirm \
    switch-tools \
    hactool \
    switch-curl \
    switch-jansson \
    switch-minizip \
    switch-zlib \
    switch-mbedtls && \
    dkp-pacman -Scc --noconfirm

# Create non-root atmosphere user with passwordless sudo
RUN useradd -m atmosphere && \
    echo "atmosphere ALL=(ALL) NOPASSWD: ALL" >> /etc/sudoers

USER atmosphere
WORKDIR /work
