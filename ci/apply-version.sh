#!/usr/bin/env bash
#
# Write a version into every place this repo records it and refresh the
# upstream pins declared in .acap.json.
#
# Usage: ci/apply-version.sh <version> [upstream-version] [release]
#
# release names the CHANGELOG.md section; it defaults to the version. A
# mirror repo's own release of an unchanged upstream is <upstream>-N
# (1.104.7-1).

set -euo pipefail

cd "$(dirname "$0")/.."

VERSION=${1:?version required}
UPSTREAM=${2:-}
RELEASE=${3:-$VERSION}

CONFIG=.acap.json
cfg() { jq -r "$1" "$CONFIG"; }

# The upstream version this tree builds from: its first pin or Go module. A repo
# without a pin follows upstream with its own version.
built_upstream() {
	local file arg module
	file=$(cfg '.pins[0].file // .upstream.goMod // empty')
	arg=$(cfg '.pins[0].arg // empty')
	module=$(cfg '.pins[0].goModule // .upstream.module // empty')
	if [ -n "$arg" ] && [ -f "$file" ]; then
		sed -n "s/^ARG $arg=//p" "$file" | head -1
	elif [ -n "$module" ] && [ -f "$file" ]; then
		awk -v m="$module" '{ for (i = 1; i < NF; i++) if ($i == m) { print $(i + 1); exit } }' "$file"
	else
		file=$(find . -path '*/app/manifest.json' -not -path './node_modules/*' | sort | head -1)
		[ -z "$file" ] || jq -r '.acapPackageConf.setup.version | split("-")[0]' "$file"
	fi
}
BUILT_BEFORE=$(built_upstream)

# ACAP 3 version fields are numbers: a release suffix (1.104.7-1) is left out.
IFS='.' read -r MAJOR MINOR MICRO <<<"${VERSION%%-*}"

while IFS= read -r manifest; do
	[ -n "$manifest" ] || continue
	tmp=$(mktemp)
	jq --arg v "$VERSION" '.acapPackageConf.setup.version = $v' "$manifest" >"$tmp"
	mv "$tmp" "$manifest"
	echo "version $VERSION -> $manifest"
done < <(find . -path '*/app/manifest.json' -not -path './node_modules/*' | sort)

while IFS= read -r conf; do
	[ -n "$conf" ] || continue
	sed -i.bak -E \
		-e "s/^APPMAJORVERSION=.*/APPMAJORVERSION=$MAJOR/" \
		-e "s/^APPMINORVERSION=.*/APPMINORVERSION=$MINOR/" \
		-e "s/^APPMICROVERSION=.*/APPMICROVERSION=$MICRO/" \
		-e "s/^VERSION=.*/VERSION=$VERSION/" \
		"$conf"
	rm -f "$conf.bak"
	echo "version $VERSION -> $conf"
done < <(find . -path '*/app/package.conf' | sort)

pin_count=$(cfg '.pins | length')
for ((i = 0; i < pin_count; i++)); do
	file=$(cfg ".pins[$i].file")
	arg=$(cfg ".pins[$i].arg")
	prefix=$(cfg ".pins[$i].prefix // empty")
	sha_url=$(cfg ".pins[$i].sha256Url // empty")
	gomodule=$(cfg ".pins[$i].goModule // empty")
	[ -f "$file" ] || {
		echo "pin target missing: $file" >&2
		continue
	}

	# A go.mod pin has no ARG to substitute, and go refuses a bare "0.77.1", so
	# the declared prefix has to be applied here.
	if [ -n "$gomodule" ]; then
		(cd "$(dirname "$file")" && go get "$gomodule@$prefix${UPSTREAM:-$VERSION}" && go mod tidy)
		echo "go module $gomodule@$prefix${UPSTREAM:-$VERSION} -> $file"
		continue
	fi

	if [ -n "$sha_url" ]; then
		# Checksum pins track the version pin, so the tarball is fetched and
		# hashed rather than substituted.
		url=${sha_url//\$\{VERSION\}/${UPSTREAM:-$VERSION}}
		echo "hashing $url"
		value=$(curl -fsSL "$url" | sha256sum | awk '{print $1}')
	else
		value="$prefix${UPSTREAM:-$VERSION}"
	fi

	sed -i.bak -E "s|^ARG $arg=.*|ARG $arg=$value|" "$file"
	rm -f "$file.bak"
	echo "pin $arg=$value -> $file"
done

module=$(cfg '.upstream.module // empty')
gomod=$(cfg '.upstream.goMod // empty')
if [ -n "$module" ] && [ -n "$UPSTREAM" ] && [ -f "$gomod" ]; then
	(cd "$(dirname "$gomod")" && go get "$module@$UPSTREAM" && go mod tidy)
	echo "go module $module@$UPSTREAM"
fi

# Pages of ACAP 3 packages carry the version for update.js: that camera reports
# 1.16.18 for 1.16.18-3. Other pages ask the camera.
while IFS= read -r page; do
	[ -n "$page" ] || continue
	sed -i.bak -E "s|(src=\"update\.js\"[^>]* data-version=\")[^\"]*|\1$VERSION|" "$page"
	rm -f "$page.bak"
	echo "installed-version $VERSION -> $page"
done < <(grep -rlE 'src="update\.js"[^>]* data-version=' --include='*.html' . 2>/dev/null || true)

if [ -f CHANGELOG.md ] && ! grep -qE "^## \[?$RELEASE\]?( |$)" CHANGELOG.md; then
	first_heading=$(grep -n -m1 '^## ' CHANGELOG.md | cut -d: -f1 || true)
	rest_start=$first_heading
	# Notes collected under a leading "## Unreleased" ship with this version.
	unreleased=''
	if [ -n "$first_heading" ] &&
		sed -n "${first_heading}p" CHANGELOG.md | grep -qiE '^## \[?unreleased\]?[[:space:]]*$'; then
		next=$(tail -n +"$((first_heading + 1))" CHANGELOG.md | grep -n -m1 '^## ' | cut -d: -f1 || true)
		if [ -n "$next" ]; then
			rest_start=$((first_heading + next))
			unreleased=$(sed -n "$((first_heading + 1)),$((rest_start - 1))p" CHANGELOG.md | sed '/./,$!d')
		else
			rest_start=''
			unreleased=$(tail -n +"$((first_heading + 1))" CHANGELOG.md | sed '/./,$!d')
		fi
	fi
	tmp=$(mktemp)
	{
		if [ -n "$first_heading" ]; then
			head -n "$((first_heading - 1))" CHANGELOG.md
		else
			cat CHANGELOG.md
			echo
		fi
		echo "## $RELEASE - $(date +%Y-%m-%d)"
		echo
		if [ -n "$UPSTREAM" ] && [ "$(built_upstream)" != "$BUILT_BEFORE" ]; then
			echo "- Update to upstream $UPSTREAM."
		elif [ -n "$UPSTREAM" ]; then
			echo "- Changes to the app; still upstream $UPSTREAM."
		elif [ "${RELEASE%%-*}" != "$RELEASE" ]; then
			echo "- Changes to the app; still upstream ${RELEASE%%-*}."
		else
			echo "- Release $VERSION."
		fi
		[ -n "$unreleased" ] && printf '%s\n' "$unreleased"
		echo
		if [ -n "$rest_start" ]; then
			tail -n +"$rest_start" CHANGELOG.md
		fi
	} >"$tmp"
	mv "$tmp" CHANGELOG.md
	echo "changelog entry added for $RELEASE"
fi
