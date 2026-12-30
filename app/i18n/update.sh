#!/bin/bash
# After changing strings: 1) run this, 2) translate anything marked "unfinished" in pontella_*.ts, 3) run it again. Needs qt6-tools.
# The .qm files are kept in the repository so building needs no extra tools.
set -e; cd "$(dirname "$0")"
Q=${QT_TOOLS:-$(command -v qtpaths6 >/dev/null && qtpaths6 --query QT_INSTALL_BINS || echo /usr/lib/qt6/bin)}
LANGUAGES=(es ca pt_BR zh_CN zh_TW ja de fr ru)
unfinished=0
for lang in "${LANGUAGES[@]}"; do
  "$Q/lupdate" ../src ../src/macos/*.mm -no-obsolete -locations none -source-language en_US -target-language "$lang" -ts "pontella_${lang}.ts"
  "$Q/lrelease" "pontella_${lang}.ts" -qm "pontella_${lang}.qm"
  if grep -q 'type="unfinished"' "pontella_${lang}.ts"; then
    echo "Untranslated strings remain in pontella_${lang}.ts."
    unfinished=1
  fi
done
exit "$unfinished"
