# Madison Machine licensing integration

HYPERREAL keeps audio, samples, kits, the bundled editor and saved project state local. The owner's Phase 5 instruction allows one explicit online licensing action. Settings sits beside Help, Mixer and Kits. Pasting a serial asks Madison Machine to issue a signed installation certificate; after that, the plug-in verifies the certificate and its locally protected install key without network access. The audio callback reads only a prepared atomic status. No serial or certificate is saved in a DAW project.

The development build leaves `HYPERREAL_ENFORCE_LICENCE` off so existing instrument work remains playable. A release build turns it on: an unactivated instance emits silence and no MIDI output until Settings activates it. Activation changes the atomic status without reopening the DAW project. An already signed certificate remains valid offline, including after the editor is closed. The server's two-installation rule applies to active registrations; deactivation stops future certificates for that installation but cannot instantly revoke an offline perpetual certificate.

## Protocol and local files

- The client creates a random Ed25519 install key pair. The private key is protected with Windows DPAPI for the current OS user and stored outside project state under `Madison Machine/HYPERREAL/licence-v1.json` in the user application-data directory. The serial is never stored locally.
- The client signs the UTF-8 message `mm-activate-v1\n{product}\n{installPublicKey}\n{timestamp}\n{normalisedSerial}\n`. The public key and proof are base64url without padding. The timestamp is Unix milliseconds, accepted within five minutes.
- `POST /api/licensing/v1/activate` receives product `hyperreal`, serial, install public key, signature proof, timestamp and a short device label. The endpoint uses HTTPS except on localhost, returns a stable `code`, and on success returns `{payload,signature}`. The payload is base64url of the exact UTF-8 JSON signed by the service's Ed25519 key. Version 1 carries `v`, `product`, `entitlement`, `installation`, `installKey`, `issuedAt` and `keyId`.
- The native verifier checks the signature against a build-time key ID, schema, product, install public key and locally protected private key. It accepts the current and previous public keys during rotation. It performs no request during normal playback or project recall.
- Device deactivation and recovery are managed in the Madison Machine account. The Settings button opens that account in the default browser. A failed service call does not erase an existing local certificate.

## Build and key policy

The development default points to `http://localhost:3000/api/licensing/v1/activate` and trusts only the local development public key. Do not distribute that as a paid release. For a release, configure `HYPERREAL_ACTIVATION_URL` and `HYPERREAL_PORTAL_URL` as HTTPS, `HYPERREAL_TRUSTED_KEY_ID_1` and `HYPERREAL_TRUSTED_KEY_HEX_1` with the public half of the production key, then enable `HYPERREAL_ENFORCE_LICENCE`. CMake rejects an enforced build using the development key or HTTP unless `HYPERREAL_LOCAL_LICENCE_TEST` is deliberately enabled for local tests. Signing private keys remain only in the Madison service secret manager. Staging and production keys are separate.

For rotation, add the new public key as key 1 and retain the previous public key as key 2. Deploy the dual-key client before switching the service's `MM_SIGNING_KEY_ID` and private key. Keep the previous key until supported offline certificates no longer need it. A compromised signing key requires a new build and customer communication; perpetual offline certificates cannot be remotely revoked.

The C Ed25519 implementation is vendored from `orlp/ed25519` revision `b1f19fab4aebe607805620d25a5e42566ce46a0e` under its zlib licence in `third_party/ed25519/license.txt`. It is built into the plug-in, not loaded from a network source. `hyperreal_licence_crypto_smoke` uses RFC 8032 section 7.1's first Ed25519 vector and a tampered signature.
The same smoke test verifies the deterministic certificate in `tests/licensing/fixtures/v1.json`, which is copied from Madison Machine `docs/licensing-fixtures/v1.json`.

## Pending acceptance

The local VST3 and standalone build, UI build, three CTest cases and cryptography smoke test pass. A test-only native command-line harness also activated against Madison's localhost service, reloaded its saved certificate, rejected tampering and a copied binding, accepted a configured previous signing key and retained local verification after online revocation. The harness stores its fixture under a temporary test path and is never part of a release target. Complete a paid sandbox two-unit VST purchase, verify issuance and email, activate on a clean host, race three installs against two slots, and reopen a DAW project while disconnected with its editor closed. HTTPS staging and the supported installer remain required before a paid public release.
