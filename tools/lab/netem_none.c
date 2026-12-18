/* (the impairing forwarder is POSIX only: the lab's network scenarios run on macOS) */
#include "lab.h"
#include <stdio.h>
int lab_netem(const lab_opts *o) { (void)o; fprintf(stderr, "netem: not on this system\n"); return 2; }
