# Game projects

Place each game in its own directory under this folder, for example `projects/my-game/`, with an `index.html` at the project root. From the Web2PSP repository root, build an offline game with `./Web2PSP.sh --offline --build projects/my-game`.

`--online` is reserved for HTTPS builds but is currently blocked before toolchain checks or output generation. PSP firmware does not yet have a validated, supported user-mode CSPRNG path in this project. Do not replace that check with the PSP MT19937 utility, a clock, or unverified direct KIRK calls; that would put TLS session keys at risk. The PSP KIRK documentation identifies command 0xE as PRNG but also lists its internal PRNG as deterministic with an unknown function, and does not establish a PSPSDK-supported secure application API.

A project's `server/` directory is host-side server source only. It is never started by EBOOT; when included, it is inert data in the project bundle. A reachable external server will be required for a future online game.
