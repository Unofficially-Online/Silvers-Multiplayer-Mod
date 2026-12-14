//! Join precise: the join save is written and read at full precision, so a joiner starts from exact numbers. During
//! the join save X4's number-to-text calls write 17 significant digits; during the joiner's load a text of 16 or more
//! digits is read as the double whose 17 digits it names. Here: the precision that gives 17 digits, a decimal text's
//! significant digits and exponent, and whether a double's 17 digits are those. The two hooks X4 calls, the redirect
//! of X4's calls and the state they count in stay C (join_precise/c_shared.h, c_kept_fmt.h, c_kept_parse.h);
//! log10, the "%.16e" text and atoi are the C library's. History: docs/native/history/join_precise.md
mod c_api;
mod digits_read;
mod names_check;
mod precisions_compute;
mod types;
