FROM devkitpro/devkita64:20260219

ENV DEBIAN_FRONTEND=noninteractive

# Install host build dependencies (Python 2.7 + lz4 for Atmosphère, Python 3 + zip for packaging)
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    curl \
    git \
    libssl-dev \
    python2 \
    python3 \
    python3-lz4 \
    sudo \
    unzip \
    wget \
    zip \
    zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

# Ensure python/python2 and lz4==2.2.1 exist for legacy Atmosphère build scripts
RUN ln -sf /usr/bin/python2 /usr/local/bin/python2 && \
    ln -sf /usr/bin/python2 /usr/local/bin/python && \
    curl -fsSL https://pypa.io -o /tmp/get-pip.py && \
    python2 /tmp/get-pip.py && \
    pip2 install --no-cache-dir "lz4==2.2.1" && \
    rm -f /tmp/get-pip.py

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

