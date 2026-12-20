# Security

CGTerm connects to bulletin boards you do not control, so everything the
board sends (terminal output, file transfers, file names) is treated as
untrusted input.

## Reporting a problem

Please do not open a public issue for a security problem. Use GitHub's
private reporting instead: the "Report a vulnerability" button under the
Security tab of this repository. Include the CGTerm version (`cgterm -V`),
your platform, and the steps or data needed to reproduce it. Review traces, screenshots and logs locally before sharing anything. Remove passwords, private messages and any identifying details.

## Supported versions

Fixes go into the latest release only.

## Things worth knowing

- Use `tls://` and the operator's direct TLS port when available. Signal checks the certificate and hostname. Legacy TCP and Telnet expose all traffic, even manually entered passwords. A saved login needs confirmation before transmission over plain TCP.
- Use **F9** for a saved login. Signal uses the OS credential service. A locked or missing service may prevent migration of old plaintext notes. Check the startup warning and see [migration and removal](docs/SIGNAL.md#saved-logins-and-tls). Old backups and the original profile are unaffected.
- Ordinary notes, macros, clipboard contents, captures and pictures are outside the vault. Session capture stops for scripted login. Leave it off during manual authentication. Use unique passwords on each board.
- Downloads are saved under the name the board announces, inside the
  download directory. Path components, control characters and reserved
  names are rejected, existing files are never overwritten, and a leading
  dot is replaced.
- An automatic ZMODEM download asks for confirmation the first time on
  each connection.
