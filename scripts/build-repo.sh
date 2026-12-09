#!/usr/bin/env bash
set -euo pipefail

if (( $# < 2 || $# > 3 )); then
    echo "Usage: bash $0 TARGET DESTINATION [PREVIOUS_SNAPSHOT]" >&2
    exit 2
fi

# shellcheck source=scripts/target-config.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/target-config.sh" "$1"

sdk_dir=$(cd -- "$repo_root/$sdk_path" && pwd -P)
sdk_version=${XBDK_SDK_VERSION:-}
# Docker builds from a source context and always starts with an empty repository.
if (( $# == 2 )) && [[ -n ${XBOX_BUILD_CONTEXT:-} ]]; then
    sdk_context=$XBOX_BUILD_CONTEXT
    sdk_version=${sdk_version:-0}
else
    sdk_context=$(bash "$repo_root/scripts/sdk-build-context.sh" "$sdk_dir")
    sdk_version=${sdk_version:-$(bash "$repo_root/scripts/sdk-build-context.sh" "$sdk_dir" --version)}
fi
if [[ -n ${XBDK_SDK_VERSION:-} ]]; then
    # Reuse requires package metadata from the same SDK release.
    sdk_context=$(printf '%s\n' "$sdk_context" "$sdk_version" | git -C "$sdk_dir" hash-object --stdin)
fi
export XBDK_SOURCE_DIR=$sdk_dir XBDK_SDK_VERSION=$sdk_version XBDK_SDK_BUILD_CONTEXT=$sdk_context
export XBOX_SDK_PACKAGE=$sdk_package
export XBOX_ARCH=$target
export XBOX_PREFIX=/opt/xbfoundry/$target

mkdir -p -- "$(dirname -- "$2")"
destination=$(cd -- "$(dirname -- "$2")" && pwd -P)/$(basename -- "$2")
if [[ -e $destination || -L $destination ]]; then
    echo "Choose a new repository output directory: $destination" >&2
    exit 1
fi

scratch=$(mktemp -d -- "${destination}.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
previous=$scratch/previous
if [[ -n ${3:-} ]]; then
    previous=$(cd -- "$3" && pwd -P)
fi
mkdir -p -- "$scratch/recipes" "$scratch/repository"
export XBOX_BUILD_SDK_DIR=$scratch/sdk
export "$sdk_variable=$XBOX_BUILD_SDK_DIR"
export XBOX_BUILD_ROOT=$scratch/target
export XBOX_BUILD_PACMAN_CONF=$scratch/target.conf
export XBOX_BUILD_PACMAN=$repo_root/scripts/xbdk-pacman.sh
export XBOX_PACKAGE_PREFIX=$XBOX_BUILD_ROOT$XBOX_PREFIX
repository_url=$(printf '%s' "$scratch/repository" | sed 's/%/%25/g; s/ /%20/g; s/#/%23/g; s/?/%3F/g')
cat > "$XBOX_BUILD_PACMAN_CONF" <<EOF
[options]
Architecture = $target
SigLevel = Never

[$target]
Server = file://$repository_url
EOF

# The builder records links to package names encountered earlier in the manifest.
# Stage the SDK dependencies before the SDK and the SDK before its consumers.
sdk_dependencies=$(
    cd -- "$repo_root/$recipe_dir/$sdk_package"
    depends=()
    # shellcheck source=/dev/null
    source ./PKGBUILD
    printf '%s\n' "${depends[@]%%[<=>]*}"
)

shopt -s nullglob
selected=false
for recipe in "$repo_root/$recipe_dir"/*/PKGBUILD; do
    package_dir=$(dirname -- "$recipe")
    recipe_arches=$(
        cd -- "$package_dir"
        unset arch
        # shellcheck source=/dev/null
        source ./PKGBUILD
        if [[ $(declare -p arch 2>/dev/null) != 'declare -a '* || -z ${arch[0]:-} ]]; then
            printf 'Set the arch array in %s\n' "$recipe" >&2
            exit 1
        fi
        printf '%s\n' "${arch[@]}"
    )
    if ! grep -Fxq -e "$target" -e any <<< "$recipe_arches"; then
        printf 'Skipping %s for %s\n' "$(basename -- "$package_dir")" "$target"
        continue
    fi
    name=$(basename -- "$package_dir")
    if [[ $name == "$sdk_package" ]]; then
        order=01
    elif grep -Fxq -- "$name" <<< "$sdk_dependencies"; then
        order=00
    else
        order=10
    fi
    cp -R -- "$package_dir" "$scratch/recipes/$order-$name"
    selected=true
done

if [[ $selected == false ]]; then
    printf 'No package recipes selected for %s\n' "$target" >&2
    exit 1
fi

cd -- "$scratch"
build-pacman-repo print-config \
    --repository repository/"$target.db.tar.gz" \
    --container recipes \
    --require-pkgbuild \
    --with-arch-filter "$target" \
    --with-clean-before-build true \
    --with-force-rebuild "${NXDK_REBUILD_ALL:-false}" \
    --with-check enabled \
    --with-pacman "$repo_root/scripts/xbox-makepkg-pacman.sh" \
    --with-dereference-database-symlinks true \
    > build-pacman-repo.yaml
build-pacman-repo build --build-only --previous "$previous" --build-context "$sdk_context"
mv -T -- repository "$destination"
