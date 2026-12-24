#!/bin/sh
# Resolves the Nox source tree. NOX_ROOT wins. Otherwise the sibling
# checkout that contains include/nox_embed.h is used. No personal path
# is written into this script.

nox_root() {
  repo=$1
  if [ -n "${NOX_ROOT:-}" ]; then
    if [ ! -f "$NOX_ROOT/include/nox_embed.h" ]; then
      echo "NOX_ROOT does not contain include/nox_embed.h" >&2
      return 1
    fi
    printf '%s\n' "$NOX_ROOT"
    return 0
  fi
  sibling=$(
    if CDPATH= cd -- "$repo/../nox-lang" 2>/dev/null; then
      pwd
    fi
  )
  if [ -n "$sibling" ] && [ -f "$sibling/include/nox_embed.h" ]; then
    printf '%s\n' "$sibling"
    return 0
  fi
  echo "NOX_ROOT is unset. Set it to the Nox source tree that contains include/nox_embed.h." >&2
  return 1
}

# Resolves only the directory that contains nox_embed.h. Header-only checks do
# not need the Nox source tree: the installed noxc ships the same header.
nox_include_dir() {
  repo=$1
  if [ -n "${NOX_ROOT:-}" ]; then
    source_root=$(nox_root "$repo") || return 1
    printf '%s\n' "$source_root/include"
    return 0
  fi
  if source_root=$(nox_root "$repo" 2>/dev/null); then
    printf '%s\n' "$source_root/include"
    return 0
  fi
  if installed=$(command -v noxc 2>/dev/null); then
    installed="$(dirname "$(dirname "$installed")")/include"
    if [ -f "$installed/nox_embed.h" ]; then
      printf '%s\n' "$installed"
      return 0
    fi
  fi
  echo "nox_embed.h was not found. Install noxc or set NOX_ROOT to the Nox source tree." >&2
  return 1
}
