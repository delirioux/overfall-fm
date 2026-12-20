/* SPDX-License-Identifier: GPL-3.0-only */
/* Overfall FM's version: the splash, MENU, the package and the release (the workflow reads SA_VERSION here) */
#ifndef SA_VERSION_H
#define SA_VERSION_H
#define SA_VERSION "0.7.2"
#define SA_BASE "FELUCCA 1.8.4"                     /* what it is built on (MENU) */
#ifndef SA_BUILD                                    /* the build: the commit (tools/build.py), as in the package's name */
#define SA_BUILD "LOCAL"
#endif
#endif
