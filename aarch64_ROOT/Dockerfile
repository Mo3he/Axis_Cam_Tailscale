ARG ARCH=aarch64
ARG VERSION=1.15.1
ARG UBUNTU_VERSION=22.04
ARG REPO=axisecp
ARG SDK=acap-native-sdk
ARG IPTABLES_VERSION=1.8.13

# AXIS OS ships an iptables without the MASQUERADE and mark extensions, which
# tailscaled needs to NAT subnet-routed traffic in kernel mode (the kernel has
# the modules). Build a full one with the SDK toolchain: legacy backend only,
# extensions built in, linked against the camera's libc.
FROM $REPO/$SDK:$VERSION-$ARCH-ubuntu$UBUNTU_VERSION AS iptables
ARG IPTABLES_VERSION
ADD --checksum=sha256:1afcd33da9e8f913ace6a2126788162e207e26f5d5e29c6573c0e581ffc58b99 \
    https://www.netfilter.org/projects/iptables/files/iptables-${IPTABLES_VERSION}.tar.xz /src/
WORKDIR /src
RUN tar xf iptables-$IPTABLES_VERSION.tar.xz && cd iptables-$IPTABLES_VERSION && \
    . /opt/axis/acapsdk/environment-setup* && \
    ./configure --host="$OECORE_TARGET_ARCH-linux" --prefix=/usr --disable-nftables --enable-static \
        --disable-shared --disable-libipq --disable-bpf-compiler --disable-nfsynproxy >/dev/null && \
    make -j"$(nproc)" >/dev/null && \
    install -D -m 0755 iptables/xtables-legacy-multi /out/xtables-legacy-multi && \
    "$STRIP" /out/xtables-legacy-multi && \
    install -m 0644 COPYING /out/COPYING && \
    for c in iptables iptables-save iptables-restore ip6tables ip6tables-save ip6tables-restore; do \
        printf '#!/bin/sh\nexec "$(dirname "$0")/xtables-legacy-multi" %s "$@"\n' "$c" >/out/$c && chmod 0755 /out/$c; \
    done

FROM $REPO/$SDK:$VERSION-$ARCH-ubuntu$UBUNTU_VERSION

COPY common/app /opt/app/
COPY aarch64_ROOT/app/manifest.json /opt/app/manifest.json
WORKDIR /opt/app
# The package's LICENSE, which the camera shows: this app's license, then
# Tailscale's (lib/THIRD_PARTY.txt, written by build.sh).
COPY LICENSE /opt/app/LICENSE
ARG IPTABLES_VERSION
COPY --from=iptables /out/ /opt/app/lib/iptables/
RUN cat lib/THIRD_PARTY.txt >> LICENSE && rm lib/THIRD_PARTY.txt && \
    printf '\n\niptables %s (netfilter.org, unmodified; GPL-2.0, lib/iptables/COPYING;\nsource: https://www.netfilter.org/projects/iptables/)\n' "$IPTABLES_VERSION" >> LICENSE
RUN aarch64-linux-gnu-strip -s lib/tailscale lib/tailscaled
# AXIS OS sends no caching rules with the .js and .css files, so after an update a
# browser could go on using those of the version before. The pages therefore ask
# for them with a fingerprint of the page files behind the name.
RUN v=$(find /opt/app/html -type f | LC_ALL=C sort | xargs cat | md5sum | cut -c1-8) && \
    find /opt/app/html -name '*.html' -exec sed -i -E "s/((href|src)=\"[^\":?#]+\.(js|css))\"/\1?v=$v\"/g" {} + && \
    grep -rqF "?v=$v" /opt/app/html

RUN . /opt/axis/acapsdk/environment-setup* && acap-build -a Tailscale_VPN_run ./
