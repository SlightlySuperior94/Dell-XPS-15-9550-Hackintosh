#!/usr/bin/env python3
"""check_netfetch.py <net dir> [--scripts <dir>...] [--exempt <file>] : blocking gate for the netfetch folder (16 Dec 2026).

Fails (exit 1) unless, for every Mac OS X / macOS release 10.4 (Darwin 8) to 26 (Darwin 25), the binary netfetch.sh
picks there can run there and reach the modern web:
  net/      netfetch.sh, bin/curl, bin/shasum, bin/openssl, curl-i386, curl-x86_64, nfhash-i386, nfhash-x86_64,
            cacert.pem, SHA256SUMS present; every file matches SHA256SUMS; wrappers and netfetch.sh pass sh -n / bash -n.
  i386      (Darwin 8-18): thin i386 MH_EXECUTE in the classic dyld format (LC_UNIXTHREAD; no LC_MAIN,
            LC_DYLD_INFO, LC_BUILD_VERSION, chained fixups), flat namespace, /usr/lib/libSystem.B.dylib its only
            library, every import in the 10.4 list (tiger-libSystem-netfetch.tbd beside this script), none with a
            $UNIX2003 / $INODE64 / $DARWIN_EXTSN / $1050 variant, none from the post-10.4 deny list.
  x86_64    (Darwin 19-25): thin x86_64 MH_EXECUTE, minimum OS <= 10.15, libSystem only, ad-hoc signed.
  roots     cacert.pem: >= 100 certificates, ISRG Root X1/X2, DigiCert Global Root G2, USERTrust RSA, GTS Root R1,
            Amazon Root CA 1 and Apple Root CA present; DST Root CA X3 absent; Mozilla date line present. When an
            openssl binary is on PATH, also: no certificate already expired.
  scripts   (--scripts): every .command / .sh below the given folders that runs curl carries the netfetch block,
            unless listed in --exempt (one file name per line, HTTP-only diagnostics).
Prints one line per check and a summary. Pure Python 3 (runs on the Mac and in the cloud)."""
import hashlib, os, re, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DENY_POST104 = {  # libSystem functions that 10.4 does not have (first release in brackets)
    '_clock_gettime', '_clock_gettime_nsec_np', '_getentropy', '_arc4random_buf', '_arc4random_uniform',  # 10.12 / 10.7
    '_memset_s', '_strnlen', '_strndup', '_getline', '_getdelim', '_dprintf', '_posix_memalign', '_fstatat',
    '_openat', '_mkostemp', '_pthread_setname_np', '_timingsafe_bcmp', '_explicit_bzero', '_accept4', '_pipe2',
    '_os_log_create', '___darwin_check_fd_set_overflow', '___stack_chk_fail', '___stack_chk_guard', '___chkstk_darwin',
    '___udivdi3', '___divdi3', '___umoddi3', '___moddi3', '_mkstemps', '_stpncpy', '_strsignal_r', '_qsort_r',
    '_vdprintf', '_wcsnlen', '_fmemopen', '_open_memstream', '_futimens', '_utimensat', '_dispatch_once_f',
}
LC_SEGMENT, LC_SYMTAB, LC_UNIXTHREAD, LC_DYSYMTAB, LC_LOAD_DYLIB = 0x1, 0x2, 0x5, 0xB, 0xC
LC_SEGMENT_64, LC_CODE_SIGNATURE, LC_DYLD_INFO, LC_DYLD_INFO_ONLY = 0x19, 0x1D, 0x22, 0x80000022
LC_MAIN, LC_BUILD_VERSION, LC_VERSION_MIN_MACOSX = 0x80000028, 0x32, 0x24
LC_DYLD_CHAINED_FIXUPS, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB = 0x80000034, 0x80000018, 0x8000001F
fails = []


def check(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        fails.append(what)
    return ok


def macho(path):
    d = open(path, 'rb').read()
    magic = struct.unpack_from('<I', d, 0)[0]
    is64 = magic == 0xFEEDFACF
    if magic not in (0xFEEDFACE, 0xFEEDFACF):
        return None
    cpu, sub, ftype, ncmds, sizeofcmds, flags = struct.unpack_from('<iiIIII', d, 4)
    off = 32 if is64 else 28
    cmds, dylibs, minos, syms = [], [], None, []
    for _ in range(ncmds):
        cmd, cs = struct.unpack_from('<II', d, off)
        cmds.append(cmd)
        if cmd in (LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB):
            no = struct.unpack_from('<I', d, off + 8)[0]
            dylibs.append(d[off + no:off + cs].split(b'\0')[0].decode())
        elif cmd == LC_BUILD_VERSION:
            minos = struct.unpack_from('<I', d, off + 12)[0]
        elif cmd == LC_VERSION_MIN_MACOSX:
            minos = struct.unpack_from('<I', d, off + 8)[0]
        elif cmd == LC_SYMTAB:
            symoff, nsyms, stroff, strsize = struct.unpack_from('<IIII', d, off + 8)
            esz = 16 if is64 else 12
            for i in range(nsyms):
                sx, typ = struct.unpack_from('<IB', d, symoff + esz * i)
                if typ & 0xE0:
                    continue                                   # stabs
                name = d[stroff + sx:d.index(b'\0', stroff + sx)].decode()
                syms.append((name, typ))
        off += cs
    undef = sorted({n for n, t in syms if (t & 0x0E) == 0 and t & 1})
    return dict(cpu=cpu, ftype=ftype, flags=flags, cmds=cmds, dylibs=dylibs, minos=minos, undef=undef, data=d)


def tbd_symbols(path):
    s = open(path).read()
    return set(re.findall(r"'?(_[A-Za-z0-9_$]+)'?", s.split('symbols:', 1)[1]))


def ver(v):
    return '%d.%d' % (v >> 16, (v >> 8) & 0xFF) if v is not None else '?'


def main(argv):
    net = argv[0]
    scripts, exempt = [], set()
    i = 1
    while i < len(argv):
        if argv[i] == '--scripts':
            i += 1
            while i < len(argv) and not argv[i].startswith('--'):
                scripts.append(argv[i]); i += 1
        elif argv[i] == '--exempt':
            exempt = {l.strip() for l in open(argv[i + 1]) if l.strip() and not l.startswith('#')}; i += 2
        else:
            sys.exit('usage: check_netfetch.py <net dir> [--scripts <dir>...] [--exempt <file>]')

    need = ['netfetch.sh', 'bin/curl', 'bin/shasum', 'bin/openssl', 'curl-i386', 'curl-x86_64', 'nfhash-i386',
            'nfhash-x86_64', 'cacert.pem', 'SHA256SUMS']
    for f in need:
        check(os.path.isfile(os.path.join(net, f)), 'present: net/' + f)
    if os.path.isfile(os.path.join(net, 'SHA256SUMS')):
        n = 0
        for line in open(os.path.join(net, 'SHA256SUMS')):
            h, f = line.split(None, 1)
            f = f.strip().lstrip('*')
            p = os.path.join(net, f)
            check(os.path.isfile(p) and hashlib.sha256(open(p, 'rb').read()).hexdigest() == h, 'sha256: net/' + f)
            n += 1
        check(n >= len(need) - 1, f'SHA256SUMS lists {n} files')
    for f in ('netfetch.sh', 'bin/curl', 'bin/shasum', 'bin/openssl'):
        p = os.path.join(net, f)
        for sh in ('sh', 'bash'):
            r = subprocess.run([sh, '-n', p], capture_output=True)
            check(r.returncode == 0, f'{sh} -n net/{f}')
    for f in ('bin/curl', 'bin/shasum', 'bin/openssl', 'curl-i386', 'curl-x86_64', 'nfhash-i386', 'nfhash-x86_64'):
        p = os.path.join(net, f)
        check(os.path.isfile(p) and os.stat(p).st_mode & 0o111 == 0o111, f'mode 755: net/{f}')

    tiger = tbd_symbols(os.path.join(HERE, 'tiger-libSystem-netfetch.tbd'))
    for b in ('curl-i386', 'nfhash-i386'):
        m = macho(os.path.join(net, b))
        if not check(m is not None and m['cpu'] == 7 and m['ftype'] == 2, f'{b}: thin i386 executable'):
            continue
        new = {LC_MAIN, LC_DYLD_INFO, LC_DYLD_INFO_ONLY, LC_BUILD_VERSION, LC_DYLD_CHAINED_FIXUPS, LC_SEGMENT_64}
        check(LC_UNIXTHREAD in m['cmds'] and not new & set(m['cmds']), f'{b}: classic dyld format (10.4/10.5 dyld)')
        check(not m['flags'] & 0x80, f'{b}: flat namespace (no MH_TWOLEVEL)')
        check(m['dylibs'] == ['/usr/lib/libSystem.B.dylib'], f'{b}: libSystem.B.dylib only ({m["dylibs"]})')
        bad = [s for s in m['undef'] if s not in tiger]
        check(not bad, f'{b}: {len(m["undef"])} imports, all in the 10.4 list' + (f' (not: {bad[:8]})' if bad else ''))
        suf = [s for s in m['undef'] if '$' in s]
        check(not suf, f'{b}: no $-suffixed (10.5+) symbol variants' + (f' ({suf[:6]})' if suf else ''))
        den = sorted(set(m['undef']) & DENY_POST104)
        check(not den, f'{b}: nothing from the post-10.4 deny list' + (f' ({den})' if den else ''))
    for b in ('curl-x86_64', 'nfhash-x86_64'):
        m = macho(os.path.join(net, b))
        if not check(m is not None and m['cpu'] == 0x01000007 and m['ftype'] == 2, f'{b}: thin x86_64 executable'):
            continue
        check(m['minos'] is not None and m['minos'] <= 0x000A0F00, f'{b}: minimum macOS {ver(m["minos"])} <= 10.15')
        check(m['dylibs'] == ['/usr/lib/libSystem.B.dylib'], f'{b}: libSystem.B.dylib only ({m["dylibs"]})')
        check(LC_CODE_SIGNATURE in m['cmds'], f'{b}: ad-hoc signed (LC_CODE_SIGNATURE)')

    # per-OS matrix: what netfetch.sh picks on each release (same rule as nf_init: Darwin 8-18 i386, 19+ x86_64)
    names = {8: '10.4', 9: '10.5', 10: '10.6', 11: '10.7', 12: '10.8', 13: '10.9', 14: '10.10', 15: '10.11',
             16: '10.12', 17: '10.13', 18: '10.14', 19: '10.15', 20: '11', 21: '12', 22: '13', 23: '14', 24: '15',
             25: '26'}
    src = open(os.path.join(net, 'netfetch.sh')).read()
    check("[89].*|1[0-8].*) _nfa=i386" in src, 'netfetch.sh: Darwin 8-18 -> i386, later -> x86_64')
    for dv in range(8, 26):
        arch = 'i386' if dv <= 18 else 'x86_64'
        m = macho(os.path.join(net, 'curl-' + arch))
        ok = m is not None and (arch == 'i386' and LC_UNIXTHREAD in m['cmds'] or
                                arch == 'x86_64' and m['minos'] is not None and m['minos'] <= 0x000A0F00)
        check(ok, f'matrix: macOS {names[dv]} (Darwin {dv}) runs net/curl-{arch}' + ('' if arch == 'i386' else ', system curl if it cannot'))

    pem = open(os.path.join(net, 'cacert.pem')).read()
    n = pem.count('-----BEGIN CERTIFICATE-----')
    check(n >= 100, f'cacert.pem: {n} root certificates')
    for want in ('ISRG Root X1', 'ISRG Root X2', 'DigiCert Global Root G2', 'USERTrust RSA Certification Authority',
                 'GTS Root R1', 'Amazon Root CA 1', 'Apple Root CA'):
        check(re.search(r'^' + re.escape(want) + r'\n=+\n', pem, re.M) is not None, f'cacert.pem: has {want}')
    check('DST Root CA X3' not in pem, 'cacert.pem: no DST Root CA X3 (expired 2021)')
    md = re.search(r'Certificate data from Mozilla as of: (.*)', pem)
    check(md is not None, 'cacert.pem: Mozilla date ' + (md.group(1) if md else '?'))
    try:
        blocks = re.findall(r'-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----\n', pem, re.S)
        expired = 0
        for blk in blocks:
            r = subprocess.run(['openssl', 'x509', '-noout', '-checkend', '0'], input=blk.encode(), capture_output=True)
            expired += r.returncode != 0
        check(expired == 0, f'cacert.pem: {len(blocks)} checked with openssl, {expired} expired')
    except FileNotFoundError:
        print('skip  cacert.pem expiry (no openssl on PATH)')

    if scripts:
        mark = '# netfetch-block 1 '
        curl_re = re.compile(r'^(?!\s*#).*(?<![\w/.-])curl\s', re.M)
        for root in scripts:
            for dp, dn, fn in os.walk(root):
                dn[:] = [x for x in dn if x not in ('_xfer', '__pycache__', 'net') and not x.startswith('pre-')]
                for f in fn:
                    if not f.endswith(('.command', '.sh')) or f == 'netfetch.sh':
                        continue
                    p = os.path.join(dp, f)
                    try:
                        s = open(p, errors='replace').read()
                    except OSError:
                        continue
                    if not curl_re.search(s):
                        continue
                    if f in exempt:
                        print(f'skip  {p}: exempt (HTTP-only diagnostics)')
                        continue
                    check(mark in s, f'script uses curl and sources netfetch: {p}')
    print(f'check_netfetch: {len(fails)} failure(s)')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
