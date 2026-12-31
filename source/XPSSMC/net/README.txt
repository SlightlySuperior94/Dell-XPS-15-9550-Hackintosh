net/ - modern HTTPS for every script of the project, Mac OS X 10.4 Tiger to macOS 26 Tahoe (netfetch 2, 30 Dec 2026)

What is here
  curl-i386       curl 8.24.0 + mbedTLS 3.6.8 (TLS 1.2 and 1.3), 32-bit, classic Mach-O: 10.4 - 10.14
  curl-x86_64     the same curl, 64-bit, minimum macOS 10.15, ad-hoc signed: 10.15 - 26 (Rosetta on Apple silicon)
  nfhash-*        MD5 / SHA-1 / SHA-2 digests (10.4 and 10.5 ship OpenSSL 0.9.7: no SHA-256, and no shasum)
  cacert.pem      Mozilla's root store (curl.se extract, see the date line inside) + Apple's three public roots
  bin/curl        wrapper: runs the bundled curl with cacert.pem; the system curl where the bundled one can't run
  bin/shasum      wrapper: the system shasum when it works, nfhash otherwise (shasum -a 1|224|256|384|512 [file...])
  bin/openssl     wrapper: /usr/bin/openssl for everything, except a SHA-2 digest the system OpenSSL lacks
  netfetch.sh     sourced by the scripts: nf_init puts bin/ first on PATH and sets NF_CURL, NF_HASH, NF_TLS;
                  nf_clock fixes (as root) or reports a wrong system date; nf_describe gives one line for logs

How a script uses it (patch-netfetch1.py adds exactly this after the script's header):
  for _nfdir in "$(dirname "$0")/net" "$(dirname "$0")/../net" "$(dirname "$0")/../../net" \
      "/Library/Application Support/Acer5920G/net" "/Library/Application Support/XPSSMC/net" \
      "/Library/Application Support/LegacySMC/net"; do
      if [ -f "$_nfdir/netfetch.sh" ]; then . "$_nfdir/netfetch.sh"; nf_init "$_nfdir" || :; break; fi
  done
Every "curl", "shasum" and "openssl dgst -sha256" after that line, and in every program the script starts, gets the
modern tools. Nothing else in the script changes; Apple's plain-HTTP catalogs and CDNs keep working as before.

What it never does
  It never changes the system curl, OpenSSL, keychains, /etc/ssl or trust settings, writes nothing outside this
  folder (except, as root, setting a clock that says it is before 2026), and fetches nothing to update itself.

Why each release needs it
  10.4 - 10.8   system curl/OpenSSL 0.9.7-0.9.8 or SecureTransport without TLS 1.2: most HTTPS servers refuse them
  10.9 - 10.14  TLS 1.2 works, but the root stores are frozen in time (no ISRG Root X1/X2 on the older ones, expired
                DST Root CA X3, missing 2020s roots), so Let's Encrypt, GitHub and many CDNs fail certificate checks
  10.15 - 26    works today, but Catalina / Big Sur / Monterey stores are no longer updated; the bundled store is
                used first, the system curl is the fallback
  10.4 / 10.5   also: no SHA-256 anywhere in the system, so SHA-256 pins could not be checked

Built on Linux (clang 18, ld64.lld for x86_64, mlink32.py for i386; zig's Darwin headers, a 10.4 API-availability
gate at compile time, verify32 on the result): see BUILD.txt beside the payload. Licences: LICENSES/.
