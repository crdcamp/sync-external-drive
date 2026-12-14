# Overview

This project syncs individual directories of the user's choice to an external drive, or any target directory of your choice. The code compares the source and target directory trees, then updates the target to exactly match the source, thus copying new or changed files and removing any that no longer exist in the source.

It's essentially a worse and far less capable version of [`rsync`](https://github.com/RsyncProject/rsync/tree/master), but I like learning and now better understand file management in C.

# Usage

To get started with personal use, you'll want to clone the repo and adjust the source and target file paths found in [`main.c`](src/main.c) to your preferences:

```bash
git clone https://github.com/crdcamp/sync-external-drive.git && cd sync-external-drive
```

After you've defined your desired file paths, connect your external drive (if needed) and just make and run:

```bash
make && make run
```

# Limitations and Issues

* Only works on MacOS.
* Since this is designed for my personal use, regular files, symlinks, and directories are the only supported file types. Throw anything else at it and the code will exit with an error code.
* There is no rename check. Directories with changed names are deleted and the original is copied over:
  * *Depending on whether or not I chose to use `rsync` with my next project involving syncing directories over a network, I might return to this project and address this issue of extreme inefficiency.*

# Notes for future coding and a potential return to this project

**A lot was learned here:**
* Memory arena initialization and utilization.
* C file management, file hierarchies, and (as a result), the usage of `fts` for navigating file hierarchies.
* Recursion... which in hindsight likely could be handled by `fts` if the code was restructured properly.
* Debugging using `AddressSanitizer`.

... but a **lot** of the complexity of this project could be fixed with a data-oriented programming approach (which I might actually do in the future).

To begin with, the if/else branching is excessive and unnecessary, but I think it's fair to say that it was worth going through this learning curve in order to see the foundational errors of this approach. I've learned from [Richard Fabian's Data-Oriented Design](https://www.dataorienteddesign.com/dodbook.pdf) that instead of continuously checking the same file parameters, this is something that could be summarized into a logical table. Most of those if/else checks would, as a result, be implicitly evaluated by just checking/assigning indices.

How would this exactly work? I can't say right off the top of my head, but I can see how overlapping indices in a table could be a replacement representation of 90% of these if/else statements. As a result, I could **greatly** reduce the "cyclomatic complexity" (such a cool phrase) of the code, and as a result **significantly** reduce the computational load of the code's logic. It's gonna be some time until I fully understand how to do this, so it likely the DoD concepts won't be implemented here.

While the bottleneck admittedly isn't the code logic here, and more so the read/write speed of the files, why wouldn't I make this better if I know I can?
