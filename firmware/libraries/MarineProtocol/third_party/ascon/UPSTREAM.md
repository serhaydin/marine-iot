# Ascon-AEAD128 reference implementation

Upstream: https://github.com/ascon/ascon-c
Pinned revision: 446347f21b209f3921c65ece70027c366cbe1693
Standard: NIST SP 800-232 (final), https://csrc.nist.gov/pubs/sp/800/232/final
License: CC0 1.0 Universal (see LICENSE).

The portable C reference source and headers are copied without modifications
from `crypto_aead/asconaead128/ref/`, with the API declaration header from
`tests/crypto_aead.h`. The `implementors.txt` file preserves upstream credits.
The source is under `src/vendor/ascon/`. Optional debug-only `printstate.c`
is intentionally excluded; do not define ASCON_PRINT_STATE because it would
expose secret and plaintext state and is not part of this build.

The upstream known-answer test file is stored without modification at
`firmware/tests/host/vectors/ascon-aead128.txt` (Git blob
`59c21f0a13209f95567a06e3f9066a38ce223a16`). These are upstream project test
vectors, not a claim of NIST validation or certification.

This commit imports the cryptographic dependency only. The KAT runner,
C++ wrapper, nonce construction, authenticated packet handling and persistent
counter are separate work. Do not use the raw decryption output before
successful tag verification. The active firmware remains unchanged.
