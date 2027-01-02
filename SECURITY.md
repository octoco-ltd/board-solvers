# Security

The solvers read files that may come from untrusted sources: KiCad boards and question files. If a file makes a solver crash, hang, use all memory or write where it shouldn't, please report it privately. On the **Security** tab of this repository, choose **Report a vulnerability**. Attach the smallest file that shows the problem, and don't include boards that you aren't allowed to share.

Wrong results aren't security problems. Please report them with the *Wrong result* issue form.

The solvers never use the network. The test suite only uses it to download third-party boards and power grids, and verifies each one against a fixed SHA-256 checksum.

`tools/box` runs a program without network access, and on macOS also without access to your keys. On Linux it needs `unshare`. Where that isn't allowed, which is the default on Ubuntu 24.04, it prints a warning and runs the program with network access.
