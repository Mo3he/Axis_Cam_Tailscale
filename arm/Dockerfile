ARG ARCH=armv7hf
ARG VERSION=12.10.0
ARG UBUNTU_VERSION=24.04
ARG REPO=axisecp
ARG SDK=acap-native-sdk

FROM ${REPO}/${SDK}:${VERSION}-${ARCH}-ubuntu${UBUNTU_VERSION}

COPY common/app /opt/app/
COPY arm/app/manifest.json /opt/app/manifest.json
WORKDIR /opt/app
# The package's LICENSE, which the camera shows: this app's license, then
# Tailscale's (lib/THIRD_PARTY.txt, written by build.sh).
COPY LICENSE /opt/app/LICENSE
RUN cat lib/THIRD_PARTY.txt >> LICENSE && rm lib/THIRD_PARTY.txt
ENV EXTRA_CFLAGS=-DHAS_PROXY_PORTS
RUN arm-linux-gnueabihf-strip -s lib/tailscale lib/tailscaled
RUN . /opt/axis/acapsdk/environment-setup* && acap-build -a Tailscale_VPN_run ./
