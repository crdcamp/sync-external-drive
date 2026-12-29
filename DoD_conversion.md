# Data-Oriented Design Conversion

You can conduct a data-oriented design conversion by saving every command from `dirs_sync()` into copy and deletion tables with their associated function call and file path (remember - existential processing). This means separate tables for file copies/deletions and directory copies/deletions. A call to the function would also somehow be associated with the table, OR, the function would still be external to the table, and you'd just iteratively call the function for each entry in the table.

That way, you are repeating the same function calls, and therefore possibly making things easier on the cache (not sure about this claim, need more understanding to say for certain).

Even more interestingly, this gives way to introduce a confirmation/cancellation ability in the code. If all operations are preloaded before they are executed, then you could confirm with the user whether or not they want to execute, and you can also spot if files are being relocated, rather than deleted or copied.

**This** is likely the path forward.

**Imporant note:** You might want to consider changing relevant `char *`s to `const char *`s to ensure they're read-only. Not sure how big or small of an issue this is at the moment though.
