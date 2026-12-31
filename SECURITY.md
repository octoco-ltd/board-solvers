# Security

These programs read files that may come from strangers: a KiCad board, a question file. A file that makes one crash, hang, use all
memory or write where it shouldn't is a security problem. Please report it privately: on the **Security** tab of this repository,
choose **Report a vulnerability**. Add the smallest file that shows it, and leave out boards that aren't yours to share.

A wrong answer isn't a security problem, but we want to know just as much. Open an issue with the *Wrong answer* form.

The solvers never use the network. `tools/box` runs a program without one, and on a Mac without access to your keys. On Linux that needs `unshare`; where
that isn't allowed, as on Ubuntu 24.04 by default, it says so and runs the program with a network. The exam uses the
network only to fetch other people's boards and grids, each checked against a fixed SHA-256.
