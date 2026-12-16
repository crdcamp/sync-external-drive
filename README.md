# Overview

This project syncs individual directories of the user's choice to an external drive (or any target directory of your choice) with a strong focus on programming efficiency. The code procedurally compares the source and target directory trees while updating the target to exactly match the source, thus copying new or changed files and removing any that no longer exist in the source.

It's essentially a worse and far less capable version of [`rsync`](https://github.com/RsyncProject/rsync/tree/master), but I like learning and now better understand several things about C programming as a result.

# Usage

To get started with personal use, you'll want to clone the repo and adjust the source and target file paths found in [`main.c`](src/main.c) to your preferences:

```bash
git clone https://github.com/crdcamp/sync-external-drive.git && cd sync-external-drive
```

After you've defined your desired file paths, connect your external drive (if needed) and just make and run:

```bash
make && make run
```

## Limitations

* **Only works on MacOS:** File copying operations use `copyfile`, which is explicitly Apple software. This may be addressed if the code is reused for my future networking project.
* **Limited file types:** Since this is designed for my personal use, regular files, symlinks, and directories are the only supported file types. Throw anything else at it and the code will exit with an error code.
* **No file rename check**: Directories with changed names are deleted and the original is copied over:
  * *Note: Depending on whether or not I chose to use `rsync` with my next project involving syncing directories over a network, I might return to this project and address this issue of extreme inefficiency.*
* **No rollback:** When this code starts processing, the reads and writes are executed on the fly. Whatever file edits are made to the target directory are permanent regardless of an early cancellation.

## Notes for Future Coding

**A lot was learned here:**
* [Memory arena initialization and utilization](https://www.gingerbill.org/article/2019/02/08/memory-allocation-strategies-002/).
* File hierarchy management in C, and (as a result), the usage of `fts` for navigating file hierarchies.
* Recursion... which in hindsight likely could be handled by `fts` if the code was restructured properly.
* Debugging using `AddressSanitizer`.

... but a **lot** of the complexity of this project could be fixed with a data-oriented programming approach (which I might actually do in the future).

To begin with, the if/else branching is *likely* excessive and unnecessary, but I think it's fair to say that it was worth going through this learning curve in order to see the foundational errors of this approach. I've learned from [Richard Fabian's Data-Oriented Design](https://www.dataorienteddesign.com/dodbook.pdf) that instead of continuously checking the same file parameters, this is something that could be summarized into a logical table. Most of those if/else checks would, as a result, be implicitly evaluated by a cleverly formulated table.

How would this exactly work? I can't say right off the top of my head, but I can see how analyzing the data using "existential processing" (meaning that the existence of a piece of data in a collection/table determines if it gets processed) could *likely* be applicable here. Even better, the directory tree navigation could be preloaded, resulting in existing file relocation instead of strictly deleting/copying. However, I'll need to do some more reading and digesting of the data-oriented design approach to really understand how to apply it here. By the time I get there, this project will probably be less impressive to me.

While the bottleneck admittedly isn't the code logic here, and more so the read/write speed of the files, why wouldn't I make this better if I know I can?
