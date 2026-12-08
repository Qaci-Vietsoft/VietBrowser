#!/usr/bin/env bash
# Generates a throwaway test CA and leaf certificates in <dir> at test time.
# Nothing generated here is committed (keys are ignored by .gitignore and written under runs/).
#   good      SAN IP:127.0.0.1          valid now
#   other     SAN DNS:localhost         valid now (a different certificate, for subresource tests)
#   expired   SAN IP:127.0.0.1          validity 2020-01-01 .. 2020-02-01
#   wronghost SAN DNS:wrong.example     valid now, served on 127.0.0.1 (name mismatch)
set -euo pipefail
dir="$1"
mkdir -p "$dir"
cd "$dir"
openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 7 \
  -subj "/CN=VietBrowser Spike Test CA (throwaway)" \
  -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" 2>/dev/null
mkdir -p cadb
: > cadb/index.txt
echo 1000 > cadb/serial
cat > ca.cnf <<EOF
[ ca ]
default_ca = spike
[ spike ]
dir = $PWD/cadb
database = \$dir/index.txt
serial = \$dir/serial
new_certs_dir = \$dir
certificate = $PWD/ca.pem
private_key = $PWD/ca.key
default_md = sha256
policy = anything
unique_subject = no
copy_extensions = copy
[ anything ]
commonName = supplied
[ leaf ]
basicConstraints = CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
EOF
leaf() { # name san startdate enddate
  local name="$1" san="$2" start="$3" end="$4"
  openssl req -newkey rsa:2048 -nodes -keyout "$name.key" -out "$name.csr" \
    -subj "/CN=$name.spike.test" -addext "subjectAltName=$san" 2>/dev/null
  openssl ca -batch -config ca.cnf -extensions leaf -in "$name.csr" -out "$name.pem" \
    -startdate "$start" -enddate "$end" -notext 2>/dev/null
}
now=$(date -u -d '-1 hour' +%Y%m%d%H%M%SZ)
later=$(date -u -d '+3 days' +%Y%m%d%H%M%SZ)
leaf good "IP:127.0.0.1" "$now" "$later"
leaf other "DNS:localhost" "$now" "$later"
leaf expired "IP:127.0.0.1" 20200101000000Z 20200201000000Z
leaf wronghost "DNS:wrong.example" "$now" "$later"
for c in good other expired wronghost; do
  printf '%s sha256=%s\n' "$c" "$(openssl x509 -in $c.pem -noout -fingerprint -sha256 | cut -d= -f2 | tr -d : | tr A-F a-f)"
done > fingerprints.txt
cat fingerprints.txt
