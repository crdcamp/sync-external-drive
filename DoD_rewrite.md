# DoD Rewrite
* THE FILE TYPE SHOULD ALWAYS BE THE FIRST THING DECLARED, AND DECLARED EXTERNALLY TO THE OPERATIONS:
* Every operation is dependent on the file type
* Moreover, if we determine the file type is unknown, we can avoid all of these checks prematurely.

# String Comparison == 0

When the string comparison == 0, we know that we only need:
* The source path and tar
