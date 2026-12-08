# syntax=docker/dockerfile:1
# SPDX-License-Identifier: CC0-1.0

# SPDX-FileCopyrightText: 2020-2026 Stefan Schmidt

FROM archlinux/archlinux:base-devel AS xbox-package-builder

RUN pacman -Syu --needed --noconfirm \
        clang \
        cmake \
        curl \
        lld \
        llvm \
        ninja \
        perl \
        pkgconf \
    && pacman -Scc --noconfirm

RUN curl --proto '=https' --proto-redir '=https' --retry 3 --retry-all-errors -fsSL \
        https://github.com/LizardByte/pacman-repo-builder/releases/latest/download/build-pacman-repo \
        -o /tmp/build-pacman-repo \
    && install -m755 /tmp/build-pacman-repo /usr/local/bin/build-pacman-repo \
    && rm /tmp/build-pacman-repo

COPY Makefile install.sh /sdk/
COPY bin/ /sdk/bin/
COPY lib/ /sdk/lib/
COPY LICENSES/ /sdk/LICENSES/
COPY share/ /sdk/share/
COPY tools/ /sdk/tools/
COPY scripts/ /sdk/scripts/
COPY targets/ /sdk/targets/
COPY pkgbuilds/libcxx/ /sdk/pkgbuilds/libcxx/
COPY pkgbuilds/pdclib/ /sdk/pkgbuilds/pdclib/
COPY pkgbuilds/xbdk-compiler/ /sdk/pkgbuilds/xbdk-compiler/
COPY pkgbuilds/xbdk/ /sdk/pkgbuilds/xbdk/
COPY pkgbuilds/zlib/ /sdk/pkgbuilds/zlib/
COPY pkgbuilds/lwip/ /sdk/pkgbuilds/lwip/
COPY pkgbuilds/cxxmcp/ /sdk/pkgbuilds/cxxmcp/
COPY pkgbuilds/jitterentropy/ /sdk/pkgbuilds/jitterentropy/
COPY pkgbuilds/openssl/ /sdk/pkgbuilds/openssl/
COPY pkgbuilds/ca-certificates/ /sdk/pkgbuilds/ca-certificates/
COPY pkgbuilds/ca-certificates-update/ /sdk/pkgbuilds/ca-certificates-update/
COPY pkgbuilds/libcurl/ /sdk/pkgbuilds/libcurl/
COPY pkgbuilds/driver-firmware/ /sdk/pkgbuilds/driver-firmware/
COPY pkgbuilds/libusbohci/ /sdk/pkgbuilds/libusbohci/
COPY pkgbuilds/libpng/ /sdk/pkgbuilds/libpng/
COPY pkgbuilds/libjpeg-turbo/ /sdk/pkgbuilds/libjpeg-turbo/
COPY pkgbuilds/freetype/ /sdk/pkgbuilds/freetype/
COPY pkgbuilds/sdl/ /sdk/pkgbuilds/sdl/
COPY pkgbuilds/sdl_image/ /sdk/pkgbuilds/sdl_image/
COPY pkgbuilds/sdl_ttf/ /sdk/pkgbuilds/sdl_ttf/
COPY pkgbuilds/xbox-wireless/ /sdk/pkgbuilds/xbox-wireless/
WORKDIR /sdk
RUN useradd --create-home packager \
    && mkdir /build \
    && chown packager:packager /build \
    && runuser -u packager -- env XBOX_BUILD_CONTEXT=docker MAKEFLAGS="-j$(nproc)" bash scripts/build-repo.sh xbox /build/repository \
    && printf '%s\n' '[options]' 'Architecture = xbox' 'SigLevel = Never' \
        '[xbox]' 'Server = file:///build/repository' > /tmp/pacman-xbox.conf \
    && bash scripts/xbdk-pacman.sh /packages /tmp/pacman-xbox.conf -Sy --noconfirm \
        xbdk \
        ca-certificates-update \
        cxxmcp \
        driver-firmware \
        jitterentropy \
        libcurl \
        libusbohci \
        lwip \
        openssl \
        sdl_image \
        sdl_ttf \
        xbox-wireless

FROM scratch AS xbox-packages
COPY --from=xbox-package-builder /packages/opt/xbfoundry/xbox/ /

FROM ghcr.io/xboxdev/nxdk-buildbase:git-d43557df AS builder

COPY --from=xbox-packages / /opt/xbfoundry/xbox/
ENV NXDK_DIR=/usr/src/nxdk XBOX_PACKAGE_PREFIX=/opt/xbfoundry/xbox
RUN mkdir -p "$(dirname "$NXDK_DIR")" \
    && sh "$XBOX_PACKAGE_PREFIX/share/xbdk/prepare-sdk.sh" "$NXDK_DIR"
COPY docker_entry.sh /usr/src/nxdk/
WORKDIR /usr/src/nxdk
RUN make tools -j"$(nproc)"
ARG buildparams
RUN eval "$(./bin/activate -s)" && eval "make NXDK_ONLY=y $buildparams -j$(nproc)"


FROM ghcr.io/xboxdev/nxdk-runbase:git-d43557df

RUN addgroup -g 1000 xbdk \
    && adduser -D -u 1000 -G xbdk xbdk \
    && mkdir -p /usr/src/app \
    && chown xbdk:xbdk /usr/src/app

COPY --from=builder /usr/src/nxdk/ /usr/src/nxdk/
COPY --from=xbox-packages / /opt/xbfoundry/xbox/
ENV NXDK_DIR=/usr/src/nxdk XBOX_PACKAGE_PREFIX=/opt/xbfoundry/xbox

WORKDIR /usr/src/app
USER 1000:1000

ENTRYPOINT ["/usr/src/nxdk/docker_entry.sh"]

ARG TEST_LTO=false
RUN --mount=type=bind,source=samples,target=/samples <<'EOF'
set -eu

sample_build_root=$(mktemp -d)
trap 'rm -rf "$sample_build_root"' EXIT

build_samples() {
    sample_build="$sample_build_root/$1"
    shift
    cp -R /samples "$sample_build"
    for dir in "$sample_build"/*/; do
        /usr/src/nxdk/docker_entry.sh make -C "$dir" -j"$(nproc)" "$@"
    done
}

build_samples plain
if [ "$TEST_LTO" = true ]; then
    build_samples lto CFLAGS="-O2 -flto -ffat-lto-objects" CXXFLAGS="-O2 -flto -ffat-lto-objects" LDFLAGS="-fat-lto-objects"
fi
EOF

ARG BUILD_DATE
ARG COMMIT

# Keep the image's existing OCI metadata under Common Lint's strict label policy.
# hadolint ignore=DL3050
LABEL org.opencontainers.image.created="$BUILD_DATE" \
      org.opencontainers.image.revision="$COMMIT" \
      org.opencontainers.image.documentation='https://github.com/XbFoundry/xbdk/blob/master/DOCKER_README.md' \
      org.opencontainers.image.licenses='(Apache-2.0 AND BSD-3-Clause AND CC0-1.0 AND GPL-2.0-or-later AND MIT)' \
      org.opencontainers.image.source='https://github.com/XbFoundry/xbdk' \
      org.opencontainers.image.url='https://github.com/XbFoundry/xbdk' \
      org.opencontainers.image.vendor='XboxDev'
