# BB10 GCC 9.3 cross toolchain, layered on the BB10 NDK image.
#
# Builds GCC 9.3.0 (C, C++, libstdc++) for arm-blackberry-qnx8eabi with the
# QNX patches from https://github.com/extrowerk/bb10-gcc9 (didacticode), and
# reuses the NDK's own binutils 2.24. Installs to /opt/qnx800.
#
#   docker build --platform linux/amd64 -t vaachak/bb10-gcc9 toolchain/
#
# Takes roughly 30-60 minutes on 4 cores.
ARG BASE_IMAGE=novelprofessor/bbndk
FROM --platform=linux/amd64 ${BASE_IMAGE}

USER root
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential autoconf automake texinfo flex bison m4 git \
      libgmp-dev libmpfr-dev libmpc-dev patch file wget ca-certificates \
      ninja-build python3 \
 && rm -rf /var/lib/apt/lists/*

# The engine needs CMake >= 3.16; Ubuntu 16.04 ships 3.5.
RUN wget -q https://github.com/Kitware/CMake/releases/download/v3.28.6/cmake-3.28.6-linux-x86_64.tar.gz \
 && tar xzf cmake-3.28.6-linux-x86_64.tar.gz -C /opt && rm cmake-3.28.6-linux-x86_64.tar.gz \
 && ln -s /opt/cmake-3.28.6-linux-x86_64/bin/cmake /usr/local/bin/cmake

COPY build-gcc9.sh /opt/build-gcc9.sh
RUN chmod +x /opt/build-gcc9.sh && /opt/build-gcc9.sh && rm -rf /opt/src
USER admin
ENV PATH=/opt/qnx800/bin:${PATH}
