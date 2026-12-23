ARG ARCH=aarch64
ARG VERSION=12.10.0
ARG UBUNTU_VERSION=24.04
ARG REPO=axisecp
ARG SDK=acap-native-sdk

FROM $REPO/$SDK:$VERSION-$ARCH-ubuntu$UBUNTU_VERSION

COPY common/app /opt/app/
COPY aarch64/app/manifest.json /opt/app/manifest.json
WORKDIR /opt/app
# The package's LICENSE, which the camera shows: this app's license, then
# Tailscale's (lib/THIRD_PARTY.txt, written by build.sh).
COPY LICENSE /opt/app/LICENSE
RUN cat lib/THIRD_PARTY.txt >> LICENSE && rm lib/THIRD_PARTY.txt
ENV EXTRA_CFLAGS=-DHAS_PROXY_PORTS
RUN aarch64-linux-gnu-strip -s lib/tailscale lib/tailscaled
# AXIS OS sends no caching rules with the .js and .css files, so after an update a
# browser could go on using those of the version before. The pages therefore ask
# for them with a fingerprint of the page files behind the name.
RUN v=$(find /opt/app/html -type f | LC_ALL=C sort | xargs cat | md5sum | cut -c1-8) && \
    find /opt/app/html -name '*.html' -exec sed -i -E "s/((href|src)=\"[^\":?#]+\.(js|css))\"/\1?v=$v\"/g" {} + && \
    grep -rqF "?v=$v" /opt/app/html

RUN . /opt/axis/acapsdk/environment-setup* && acap-build -a Tailscale_VPN_run ./
