#!/usr/bin/env bash
#
# Decide which version this repo should build, from .acap.json.
# Writes build/release/version/upstream to GITHUB_OUTPUT under CI, and always
# prints the decision so it can be run locally to preview.
#
# Policies:
#   mirror  the ACAP version follows the upstream version exactly. A release
#           of our own changes on the same upstream adds a suffix:
#           <upstream>-1, -2, ... (AXIS OS installs and shows it). A version
#           already ahead of upstream (from before this rule) is kept until
#           upstream passes it.
#   patch   upstream is tracked through a pin; our own last digit is bumped.
#
# Outputs version and tag (always v<version>).

set -euo pipefail

cd "$(dirname "$0")/.."

CONFIG=.acap.json
[ -f "$CONFIG" ] || {
	echo "missing $CONFIG" >&2
	exit 1
}

cfg() { jq -r "$1" "$CONFIG"; }

POLICY=$(cfg '.versionPolicy')
UPSTREAM_TYPE=$(cfg '.upstream.type')
EVENT_NAME=${EVENT_NAME:-manual}
INPUT_VERSION=${INPUT_VERSION:-}
INPUT_FORCE=${INPUT_FORCE:-false}

current_version() {
	local manifest conf
	manifest=$(find . -path '*/app/manifest.json' -not -path './node_modules/*' | sort | head -1)
	if [ -n "$manifest" ]; then
		jq -r '.acapPackageConf.setup.version' "$manifest"
		return
	fi
	conf=$(find . -path '*/app/package.conf' | sort | head -1)
	[ -n "$conf" ] && sed -n 's/^VERSION=//p' "$conf" | head -1
}

# Current value of the first pin, used by "patch" to detect upstream movement.
pin_value() {
	local file arg gomod module
	file=$(cfg '.pins[0].file // empty')
	arg=$(cfg '.pins[0].arg // empty')
	if [ -n "$file" ] && [ -n "$arg" ] && [ -f "$file" ]; then
		sed -n "s/^ARG $arg=//p" "$file" | head -1
		return
	fi
	gomod=$(cfg '.upstream.goMod // empty')
	module=$(cfg '.upstream.module // empty')
	if [ -n "$gomod" ] && [ -f "$gomod" ]; then
		# The module may appear as "require mod ver" or as "mod ver" inside a
		# require block, so take the field after the module name wherever it is.
		awk -v m="$module" '{ for (i = 1; i < NF; i++) if ($i == m) { print $(i + 1); exit } }' "$gomod"
	fi
}

# Upstream version the first pin builds from, in upstream_version's format:
# the pin's prefix (e.g. "v", "release/") is removed. Empty without a pin.
pinned_upstream() {
	local file arg module prefix value=''
	file=$(cfg '.pins[0].file // empty')
	arg=$(cfg '.pins[0].arg // empty')
	module=$(cfg '.pins[0].goModule // empty')
	prefix=$(cfg '.pins[0].prefix // empty')
	[ -n "$file" ] && [ -f "$file" ] || return 0
	if [ -n "$module" ]; then
		value=$(awk -v m="$module" '{ for (i = 1; i < NF; i++) if ($i == m) { print $(i + 1); exit } }' "$file")
	elif [ -n "$arg" ]; then
		value=$(sed -n "s/^ARG $arg=//p" "$file" | head -1)
	fi
	printf '%s\n' "${value#"$prefix"}"
}

# FFmpeg and openvpn3 publish no releases, and their tag lists contain names
# that are not versions, hence the explicit pattern per repo.
upstream_version() {
	case "$UPSTREAM_TYPE" in
	github-release)
		local tag
		tag=$(gh api "repos/$(cfg '.upstream.repo')/releases/latest" --jq '.tag_name')
		[ "$(cfg '.upstream.stripV // false')" = true ] && tag=${tag#v}
		printf '%s\n' "$tag"
		;;
	github-tag)
		gh api "repos/$(cfg '.upstream.repo')/tags?per_page=100" --paginate --jq '.[].name' |
			grep -E "$(cfg '.upstream.tagPattern')" |
			sed "s|^$(cfg '.upstream.strip // empty')||" |
			sort -V | tail -1
		;;
	go-module)
		curl -fsSL "https://proxy.golang.org/$(cfg '.upstream.module')/@latest" | jq -r '.Version'
		;;
	script)
		bash "$(cfg '.upstream.script')"
		;;
	*)
		echo ''
		;;
	esac
}

bump_patch() {
	local major minor patch
	IFS='.' read -r major minor patch <<<"$1"
	printf '%s.%s.%s\n' "${major:-0}" "${minor:-0}" "$((${patch:-0} + 1))"
}

# True when $1 is a strictly higher version than $2.
version_gt() {
	[ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$1" ]
}

CURRENT=$(current_version)
UPSTREAM=$(upstream_version || true)

BUILD=false
RELEASE=false
TARGET="$CURRENT"

# Only a higher upstream version is built. A lookup that goes wrong can name an
# older one (OpenConnect 9.20 instead of 9.21), which must never be packaged.

if [ -n "$INPUT_VERSION" ]; then
	TARGET=${INPUT_VERSION#v}
	BUILD=true
	RELEASE=true
elif [ "$POLICY" = mirror ]; then
	if [ -n "$UPSTREAM" ] && version_gt "$UPSTREAM" "${CURRENT%%-*}"; then
		# Upstream is ahead: adopt its version.
		TARGET="$UPSTREAM"
		BUILD=true
		RELEASE=true
	elif [ -n "$UPSTREAM" ] && [ -n "$(pinned_upstream)" ] && version_gt "$UPSTREAM" "$(pinned_upstream)"; then
		# Upstream moved without passing our version (a line kept ahead of
		# it): build the new upstream as the next suffix of the same version.
		BUILD=true
		RELEASE=true
	fi
elif [ "$POLICY" = patch ]; then
	if [ -n "$UPSTREAM" ] && version_gt "$UPSTREAM" "$(pin_value)"; then
		TARGET=$(bump_patch "$CURRENT")
		BUILD=true
		RELEASE=true
	fi
fi

# Pull requests build for validation but never release.
if [ "$EVENT_NAME" = pull_request ]; then
	BUILD=true
	RELEASE=false
fi

if [ "$INPUT_FORCE" = true ]; then
	BUILD=true
	RELEASE=true
fi

# Never aim at a version that is already published. Stepping forward here
# means a long build is not wasted only to be rejected by the release job:
# mirror repos step the suffix (1.104.7-1, -2, ...), others the patch. An
# explicit version input is respected as given.
if [ "$RELEASE" = true ] && [ -z "$INPUT_VERSION" ] && command -v gh >/dev/null 2>&1; then
	attempts=0
	while [ "$attempts" -lt 20 ] &&
		gh release view "v$TARGET" --json isDraft --jq '.isDraft' 2>/dev/null | grep -qx false; do
		echo "v$TARGET is already published; stepping forward"
		attempts=$((attempts + 1))
		if [ "$POLICY" = mirror ]; then
			suffix=0
			case $TARGET in *-*) suffix=${TARGET##*-} ;; esac
			TARGET="${TARGET%%-*}-$((suffix + 1))"
		else
			TARGET=$(bump_patch "$TARGET")
		fi
	done
fi
TAG="v$TARGET"

cat <<EOF
policy   : $POLICY
current  : $CURRENT
upstream : ${UPSTREAM:-n/a}
target   : $TARGET
tag      : $TAG
build    : $BUILD
release  : $RELEASE
EOF

if [ -n "${GITHUB_OUTPUT:-}" ]; then
	{
		echo "build=$BUILD"
		echo "release=$RELEASE"
		echo "version=$TARGET"
		echo "tag=$TAG"
		echo "upstream=$UPSTREAM"
	} >>"$GITHUB_OUTPUT"
fi
