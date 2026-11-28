/* netap - the pure part of Network_Apollo (the ApolloOS Network preferences: AROSTCP, wireless, mobile broadband
 * and SMB shares), shared with the host tests. Spec: docs/network-apollo-spec-2026-11-25.md. */
#ifndef NETAP_H
#define NETAP_H

#include "prefsfile.h"

/* prefsdata.h:133-170 */
#define NA_IPLEN    16
#define NA_NAMELEN  128
#define NA_SMBLEN   17
#define NA_SSIDLEN  33
#define NA_KEYLEN   65
#define NA_MAXIF    15
#define NA_MAXHOST  30
#define NA_MAXAT    5
#define NA_MAXNET   100
#define NA_MAXSRV   10

typedef struct { char name[NA_NAMELEN]; int dhcp; char ip[NA_IPLEN], mask[NA_IPLEN]; char device[NA_NAMELEN];
                 long unit; int up; } NaIf;
typedef struct { char addr[NA_IPLEN]; char names[NA_NAMELEN]; } NaHost;
typedef struct { char name[NA_NAMELEN]; char key[NA_KEYLEN]; int enc, hidden, adhoc, hex; } NaNet;
typedef struct { char device[NA_SMBLEN], host[NA_NAMELEN], service[NA_SMBLEN], user[NA_SMBLEN], group[NA_SMBLEN],
                 pass[NA_SMBLEN]; int active; } NaSrv;

/* struct TCPPrefs (prefsdata.h:235-254) */
typedef struct NaPrefs {
    NaIf ifs[NA_MAXIF]; int nif;
    int dhcp; char gate[NA_IPLEN]; char dns[2][NA_IPLEN]; char host[NA_NAMELEN], domain[NA_NAMELEN]; int autostart;
    NaHost hosts[NA_MAXHOST]; int nhost;
    NaNet nets[NA_MAXNET]; int nnet;
    char mdev[NA_NAMELEN]; long munit; char mat[NA_MAXAT][NA_NAMELEN]; char muser[NA_NAMELEN], mpass[NA_NAMELEN];
    long mtimeout; int mauto;
    int wdev; long wunit;                        /* wirelessDevice: the interface index + 1, 0 = NULL */
    NaSrv srv[NA_MAXSRV]; int nsrv;
    char srvold[NA_MAXSRV][NA_SMBLEN]; int nsrvold;   /* the shares read at start (bug 9: removed ones deleted) */
} NaPrefs;

/* enum ErrorCode (prefsdata.h:172-184) */
enum { NA_OK, NA_UNKNOWN, NA_NOT_SAVED_ENV, NA_NOT_SAVED_ENVARC, NA_NOT_COPIED_ENV, NA_NOT_COPIED_ENVARC,
       NA_NOT_RESTARTED_STACK, NA_NOT_RESTARTED_WIRELESS, NA_NOT_RESTARTED_MOBILE, NA_MULTIPLE_IFACES };

/* the drawer services the host tests give (dos.library on the Amiga) */
typedef struct NaFs {
    int (*del)(const char *path);                                /* DeleteFile */
    int (*mkdir)(const char *path);                              /* Lock or CreateDir: 1 = the drawer is there */
    int (*list)(const char *dir, char (*names)[108], int max);  /* the files of a drawer; -1 = no such drawer */
} NaFs;
void netap_fs(const NaFs *f);

void netap_defaults(NaPrefs *p);                                  /* SetDefault*Values (prefsdata.c:195-246) */
void netap_read(NaPrefs *p, const char *dir);                     /* InitNetworkPrefs' reads (prefsdata.c:1514-1523) */
int  netap_write(NaPrefs *p, int archive);                        /* SaveNetworkPrefs / UseNetworkPrefs, files only */
int  netap_server(NaSrv *s, const u8 *file, long size);           /* ReadServer (prefsdata.c:1412-1511): 1 = a share */
void netap_set_if(NaIf *f, const char *name, int dhcp, const char *ip, const char *mask, const char *dev, long unit,
                  int up);                                         /* SetInterface (prefsdata.c:1639-1652) */
void netap_set_globals(NaPrefs *p, const char *gate, const char *dns0, const char *dns1, const char *host,
                       const char *domain);                       /* SetGate .. SetDomain */

#endif
