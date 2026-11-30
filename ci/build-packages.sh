#!/usr/bin/env bash
#
# Run the repo's build and collect every .eap into releases/.
# The build command and extra env come from .acap.json.

set -euo pipefail

cd "$(dirname "$0")/.."

CONFIG=.acap.json
cfg() { jq -r "$1" "$CONFIG"; }

COMMAND=$(cfg '.build.command')

while IFS=$'\t' read -r key value; do
	[ -n "$key" ] || continue
	value=${value//\$\{VERSION\}/${VERSION:-}}
	export "$key=$value"
	echo "env $key=$value"
done < <(cfg '.build.env | to_entries[]? | [.key, .value] | @tsv')

rm -rf releases
mkdir -p releases

echo "== $COMMAND"
eval "$COMMAND"

# Repos drop packages in the root, build/, build_<arch>/ or straight into
# releases/ depending on the repo, so gather any strays and then count what
# actually ended up in releases/.
while IFS= read -r package; do
	[ -n "$package" ] || continue
	mv "$package" releases/
done < <(find . -name '*.eap' -not -path './releases/*' -not -path './.git/*')

# The SDK names a package after major.minor.micro only, so a mirror repo's
# <upstream>-N release would get the same file names as the upstream release
# it rebuilds; put the suffix back (Tailscale_VPN_1_104_7-1_aarch64.eap).
if [ "${VERSION:-}" != "${VERSION%%-*}" ]; then
	base=${VERSION%%-*}
	base=${base//./_}
	suffix=-${VERSION#*-}
	for package in releases/*"_${base}_"{aarch64,armv7hf}*.eap; do
		[ -e "$package" ] || continue
		mv "$package" "${package/_${base}_/_${base}${suffix}_}"
	done
fi

found=$(find releases -name '*.eap' | wc -l | tr -d ' ')
[ "$found" -gt 0 ] || {
	echo "no .eap produced" >&2
	exit 1
}

echo "collected $found package(s):"
ls -lh releases/
