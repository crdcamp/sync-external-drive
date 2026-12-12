# Overview

This project syncs individual directories of the user's choice to an external drive, or any target directory of your choice. The code compares the source and target directory trees, then updates the target to exactly match the source, thus copying new or changed files and removing any that no longer exist in the source.

It's essentially a worse and far less capable version of [`rsync`](https://github.com/RsyncProject/rsync/tree/master) (I'll be using `rsync` in my next project instead of this code), but I like learning and now better understand file management in C.

# Usage

To get started with personal use, you'll want to clone the repo and adjust the source and target file paths found in [`main.c`](src/main.c) to your preferences:

```bash
git clone https://github.com/crdcamp/sync-external-drive.git && cd sync-external-drive
```

After you've defined your desired file paths, just make and run:

```bash
make && make run
```

# Limitations

* Only works on MacOS.
* Since this is designed for my personal use, regular files, symlinks, and directories are the only supported file types. Throw anything else at it and the code will exit with an error code.
* There is no rename check. Directories with changed names are deleted and the originally is copied over. While I could pretty easily address this, I'm relatively satisfied with the core functionality of the project and need to move onto my next one. If I were to address this I'd be spending a lot of time changing other code and hours would go by as my OCD takes over.
