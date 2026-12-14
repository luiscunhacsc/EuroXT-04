#!/bin/sh
set -eu
for arg in works derive qbasic 'sky c' 'sky h'; do
 echo "$arg"
 /tmp/euro-probe "$arg" > /tmp/xtoutput
 grep -Ei 'state=|raster=|Microsoft \(R\) Works|Derive Algebra|Welcome to MS-DOS|op=' /tmp/xtoutput
done
