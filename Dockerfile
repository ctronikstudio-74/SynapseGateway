# Multi-stage build. The runtime image keeps the proxy, the example config, and only the shared libraries the binary loads.
FROM ubuntu:22.04 AS build

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential ca-certificates cmake curl git ninja-build pkg-config tar unzip zip \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt
RUN git clone --depth 1 https://github.com/microsoft/vcpkg.git \
    && /opt/vcpkg/bootstrap-vcpkg.sh -disableMetrics

WORKDIR /src
COPY . .
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
        -DVCPKG_TARGET_TRIPLET=x64-linux \
    && cmake --build build --target SynapseGateway \
    && mkdir -p /runtime/usr/local/bin /runtime/usr/local/lib /runtime/etc/agentgateway /runtime/etc/ssl/certs \
    && cp /src/build/SynapseGateway /runtime/usr/local/bin/SynapseGateway \
    && cp /src/config/gateway.example.toml /runtime/etc/agentgateway/gateway.toml \
    && cp /etc/ssl/certs/ca-certificates.crt /runtime/etc/ssl/certs/ca-certificates.crt \
    && ldd /src/build/SynapseGateway | awk '/=> \// { print $3 } /^\// { print $1 }' | sort -u | while read -r lib; do \
         case "$lib" in \
           */ld-linux*.so*|*/libc.so*|*/libm.so*|*/libdl.so*|*/libpthread.so*|*/librt.so*|*/libresolv.so*) ;; \
           *) cp -L "$lib" /runtime/usr/local/lib/ ;; \
         esac; \
       done

FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV LD_LIBRARY_PATH=/usr/local/lib
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates libstdc++6 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --create-home --home-dir /var/lib/agentgateway agentgateway

COPY --from=build /runtime/usr/local/bin/SynapseGateway /usr/local/bin/SynapseGateway
COPY --from=build /runtime/usr/local/lib/ /usr/local/lib/
COPY --from=build /runtime/etc/agentgateway/gateway.toml /etc/agentgateway/gateway.toml
COPY --from=build /runtime/etc/ssl/certs/ca-certificates.crt /etc/ssl/certs/ca-certificates.crt
RUN ldconfig \
    && mkdir -p /var/lib/agentgateway/data \
    && chown -R agentgateway:agentgateway /var/lib/agentgateway /etc/agentgateway

USER agentgateway
WORKDIR /var/lib/agentgateway
EXPOSE 8080 9090

HEALTHCHECK --interval=30s --timeout=3s --start-period=20s --retries=3 \
    CMD ["/usr/local/bin/SynapseGateway", "healthcheck", "8080"]

ENTRYPOINT ["/usr/local/bin/SynapseGateway"]
CMD ["/etc/agentgateway/gateway.toml"]
