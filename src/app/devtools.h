// Command-line tools for testing:
//   surco --import FILE...        import files and exit
//   surco --selftest              export/import round trip of every track
//   surco --shots DIR             render every screen to PNG (hidden window)
//   surco --bench                 CPU time per frame of each screen
// Always point SURCO_HOME at a scratch folder when using them.
#ifndef SURCO_DEVTOOLS_H
#define SURCO_DEVTOOLS_H

#include <stdbool.h>

bool dev_parse(int argc, char **argv);
bool dev_hidden(void);
bool dev_active(void);
int dev_run(void);

#endif
