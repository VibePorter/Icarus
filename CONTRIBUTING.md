# Contributing

Tasks are [issues](https://github.com/VibePorter/Icarus/issues), and an open pull request says who works on what.

1. **Pick** an [issue labelled `ready`](https://github.com/VibePorter/Icarus/issues?q=is%3Aissue+is%3Aopen+label%3Aready) that is not assigned and that no open pull request names. Open an issue first if yours is missing.
2. **Claim** it: open a draft pull request against `native-resources` of `VibePorter/Icarus` with `Closes #<issue>` in its description. GitHub needs one commit for that, an empty one will do.
3. **Work** in small commits, push often, and keep the lists of the pull request current so that somebody else could go on.
4. **Finish**: run the tests, update the docs, mark the pull request as ready for review.

If nothing was pushed for 7 days, others may take the task over. Say so in the pull request.

**Never add files of the game**, or anything made from them: no assets, extracted scripts, decompiled code, captures or recordings. Tests use data made up for them.

The rules for code, research and tests are in [AGENTS.md](AGENTS.md). How to build is in [README.md](README.md).
