/**
 * sshfs-win.c
 *
 * Copyright 2015-2021 Bill Zissimopoulos
 */
/*
 * This file is part of SSHFS-Win.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <assert.h>
#include <ctype.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>

static char *sshfs = "/usr/bin/sshfs.exe";
static const char *windows_ssh = "/cygdrive/c/Program\\ Files/OpenSSH/ssh.exe";

#define SSHFS_ARGV_MAX 256
#define SSHFS_CONFIG_MAX_OPTIONS 64

struct sshfs_config_option
{
    char name[64];
    char value[256];
    int has_value;
};

#if 0
#define execve pr_execv
static void pr_execv(const char *path, char *argv[], ...)
{
    fprintf(stderr, "%s\n", path);
    for (; 0 != *argv; argv++)
        fprintf(stderr, "    %s\n", *argv);
}
#endif

static void usage(void)
{
    fprintf(stderr,
        "usage: sshfs-win cmd SSHFS_COMMAND_LINE\n"
        "    SSHFS_COMMAND_LINE  command line to pass to sshfs\n"
        "\n"
        "usage: sshfs-win svc PREFIX X: [LOCUSER] [SSHFS_OPTIONS]\n"
        "    PREFIX              Windows UNC prefix (note single backslash)\n"
        "                        \\sshfs[.SUFFIX]\\[LOCUSER=]REMUSER@HOST[!PORT][\\PATH]\n"
        "                        \\sshfs[.SUFFIX]\\alias[\\PATH]\n"
        "                        sshfs: remote user home dir\n"
        "                        sshfs.r: remote root dir\n"
        "                        sshfs.k: legacy alias of sshfs\n"
        "                        sshfs.kr: legacy alias of sshfs.r\n"
        "    LOCUSER             local user (DOMAIN+USERNAME)\n"
        "    REMUSER             remote user\n"
        "    HOST                remote host\n"
        "    PORT                remote port\n"
        "    PATH                remote path (relative to remote home or root)\n"
        "    X:                  mount drive\n"
        "    SSHFS_OPTIONS       additional options to pass to SSHFS\n");
    exit(2);
}

static void concat_argv(char *dst[], char *src[])
{
    for (; 0 != *dst; dst++)
        ;
    for (; 0 != (*dst = *src); dst++, src++)
        ;
}

static void opt_escape(const char *opt, char *escaped, size_t size)
{
    const char *p = opt;
    char *q = escaped, *endq = escaped + size;
    for (; *p && endq > q + 1; p++, q++)
    {
        if (',' == *p || '\\' == *p)
            *q++ = '\\';
        *q = *p;
    }
    *q = '\0';
}

static char *trim_ws(char *s)
{
    char *end;
    while (*s && isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        *--end = '\0';
    return s;
}

static int host_pattern_matches(const char *pattern, const char *host)
{
    return 0 == strcmp(pattern, "*") || 0 == strcasecmp(pattern, host);
}

static const char *map_sshfs_option_name(const char *name, char *buf, size_t bufsize)
{
    struct
    {
        const char *input;
        const char *mapped;
    } known[] =
    {
        { "FollowSymlinks", "follow_symlinks" },
        { "CreateDirectoryUmask", "create_dir_umask" },
        { "CreateFileUmask", "create_file_umask" },
    };
    size_t i;
    char *q = buf;
    const char *p;

    for (i = 0; i < sizeof known / sizeof known[0]; i++)
        if (0 == strcasecmp(name, known[i].input))
            return known[i].mapped;

    if (0 == bufsize)
        return "";

    for (p = name; *p && (size_t)(q - buf + 1) < bufsize; p++)
    {
        if ('-' == *p || ' ' == *p)
        {
            *q++ = '_';
            continue;
        }

        if (isupper((unsigned char)*p))
        {
            if (q != buf && q[-1] != '_')
                *q++ = '_';
            if ((size_t)(q - buf + 1) >= bufsize)
                break;
            *q++ = (char)tolower((unsigned char)*p);
            continue;
        }

        *q++ = (char)tolower((unsigned char)*p);
    }

    *q = '\0';
    return buf;
}

static int push_arg(char *argv[], int *argc, char *arg)
{
    if (*argc >= SSHFS_ARGV_MAX - 1)
        return -1;
    argv[(*argc)++] = arg;
    argv[*argc] = 0;
    return 0;
}

static int append_sshfs_option(char *argv[], int *argc, const char *name, const char *value)
{
    char escaped[512];
    char *arg;
    int need;

    if (value && value[0])
    {
        opt_escape(value, escaped, sizeof escaped);
        need = snprintf(NULL, 0, "-o%s=%s", name, escaped);
        arg = malloc((size_t)need + 1);
        if (!arg)
            return -1;
        snprintf(arg, (size_t)need + 1, "-o%s=%s", name, escaped);
    }
    else
    {
        need = snprintf(NULL, 0, "-o%s", name);
        arg = malloc((size_t)need + 1);
        if (!arg)
            return -1;
        snprintf(arg, (size_t)need + 1, "-o%s", name);
    }

    return push_arg(argv, argc, arg);
}

static int parse_sshfs_config_options(const char *cfgpath, const char *host,
    struct sshfs_config_option opts[], int *optcount)
{
    FILE *fp;
    char line[1024];
    int active = 1;

    fp = fopen(cfgpath, "r");
    if (!fp)
        return 0;

    while (fgets(line, sizeof line, fp))
    {
        char *hash = strchr(line, '#');
        char *s = trim_ws(line);

        if (hash)
            *hash = '\0';
        s = trim_ws(s);
        if ('\0' == *s)
            continue;

        if (0 == strncasecmp(s, "Host ", 5))
        {
            char *tok = trim_ws(s + 5);
            active = 0;
            while (*tok)
            {
                char *next = tok;
                while (*next && !isspace((unsigned char)*next))
                    next++;
                if (*next)
                    *next++ = '\0';
                if (host_pattern_matches(tok, host))
                    active = 1;
                tok = trim_ws(next);
            }
            continue;
        }

        if (active && 0 == strncasecmp(s, "Option ", 7))
        {
            char mapped[64];
            char *key = trim_ws(s + 7);
            char *val = key;
            const char *name;

            while (*val && !isspace((unsigned char)*val))
                val++;
            if (*val)
                *val++ = '\0';
            val = trim_ws(val);

            if ('\0' == *key || *optcount >= SSHFS_CONFIG_MAX_OPTIONS)
                continue;

            name = map_sshfs_option_name(key, mapped, sizeof mapped);
            snprintf(opts[*optcount].name, sizeof opts[*optcount].name, "%s", name);
            opts[*optcount].has_value = '\0' != *val;
            if (opts[*optcount].has_value)
                snprintf(opts[*optcount].value, sizeof opts[*optcount].value, "%s", val);
            else
                opts[*optcount].value[0] = '\0';
            (*optcount)++;
        }
    }

    fclose(fp);
    return 0;
}

static int windows_path_to_cyg(const char *src, char *dst, size_t size)
{
    size_t i;

    if (!src || !isalpha((unsigned char)src[0]) || src[1] != ':' || size < 12)
        return -1;

    snprintf(dst, size, "/cygdrive/%c", (char)tolower((unsigned char)src[0]));
    i = strlen(dst);
    src += 2;
    while (*src && i + 2 < size)
    {
        dst[i++] = ('\\' == *src) ? '/' : *src;
        src++;
    }
    dst[i] = '\0';
    return 0;
}

static int find_sshfs_config_path(const struct passwd *pw, char *buf, size_t size)
{
    const char *userprofile = getenv("USERPROFILE");
    char cyg_profile[512];

    if (userprofile && 0 == windows_path_to_cyg(userprofile, cyg_profile, sizeof cyg_profile))
    {
        snprintf(buf, size, "%s/.ssh/sshfs_config", cyg_profile);
        return 0;
    }

    if (pw && pw->pw_dir)
    {
        snprintf(buf, size, "%s/.ssh/sshfs_config", pw->pw_dir);
        return 0;
    }

    return -1;
}

static uint32_t reg_get(const char *cls, const char *name)
{
    char regpath[256];
    int regfd;
    uint32_t value = -1;

    snprintf(regpath, sizeof regpath,
        "/proc/registry32/HKEY_LOCAL_MACHINE/Software/WinFsp/Services/%s/%s", cls, name);

    regfd = open(regpath, O_RDONLY);
    if (-1 != regfd)
    {
        if (sizeof value != read(regfd, &value, sizeof value))
            value = -1;
        close(regfd);
    }

    return value;
}

static int fixenv_and_execv(const char *path, char **argv)
{
    static char *default_environ[] = { "PATH=/bin", 0 };
    extern char **environ;
    char **oldenv, **oldp;
    char **newenv, **newp;
    size_t len, siz;
    int res;

    oldenv = environ;

    siz = 0;
    for (oldp = oldenv; *oldp; oldp++)
    {
        if (0 == strncmp(*oldp, "PATH=", 5))
        {
            len = strlen(*oldp + 5);
            siz += len + sizeof "PATH=/usr/bin:";
        }
        else
        {
            len = strlen(*oldp);
            siz += len + 1;
        }
    }
    oldp++;

    newenv = malloc((oldp - oldenv) * sizeof(char *) + siz);
    if (0 != newenv)
    {
        siz = (oldp - oldenv) * sizeof(char *);
        for (oldp = oldenv, newp = newenv; *oldp; oldp++, newp++)
        {
            *newp = (char *)newenv + siz;
            if (0 == strncmp(*oldp, "PATH=", 5))
            {
                len = strlen(*oldp + 5);
                siz += len + sizeof "PATH=/usr/bin:";
                memcpy(*newp, "PATH=/usr/bin:", sizeof "PATH=/usr/bin:" - 1);
                memcpy(*newp + sizeof "PATH=/usr/bin:" - 1, *oldp + 5, len + 1);
            }
            else
            {
                len = strlen(*oldp);
                siz += len + 1;
                memcpy(*newp, *oldp, len + 1);
            }
        }
        *newp = 0;
    }
    else
    {
        newenv = default_environ;
        newp = newenv + 1;
    }

#if 1
    res = execve(path, argv, newenv);
#else
    char **p;
    for (p = newenv; *p; p++)
        printf("%s\n", *p);
    assert(newp == p);
#endif

    if (newenv != default_environ)
        free(newenv);

    return res;
}

static int do_cmd(int argc, char *argv[])
{
    if (200 < argc)
        usage();

    char *sshfs_argv[256] =
    {
        sshfs, 0,
    };

    concat_argv(sshfs_argv, argv + 1);

    fixenv_and_execv(sshfs, sshfs_argv);
    return 1;
}

static int do_svc(int argc, char *argv[])
{
    if (3 > argc || 200 < argc)
        usage();

    struct passwd *passwd = 0, *invoking_passwd = 0;
    struct sshfs_config_option cfgopts[SSHFS_CONFIG_MAX_OPTIONS];
    char idmap[64], volpfx[256], portopt[256], remote[256], remote_userhost[256], cfgpath[1024];
    char host_for_cfg[256];
    char escaped[1024];
    char *cls, *locuser, *locuser_nodom, *userhost, *port, *root, *path, *p;
    char *sshfs_argv[SSHFS_ARGV_MAX];
    int optind = 3;
    int sshfs_argc = 0;
    int cfgcount = 0;

    snprintf(volpfx, sizeof volpfx, "--VolumePrefix=%s", argv[1]);

    /* translate backslash to forward slash */
    for (p = argv[1]; *p; p++)
        if ('\\' == *p)
            *p = '/';

    /* skip class name */
    p = argv[1];
    while ('/' == *p)
        p++;
    cls = p;
    while (*p && '/' != *p)
        p++;
    if (*p)
        *p++ = '\0';
    while ('/' == *p)
        p++;
    root = 1 == reg_get(cls, "sshfs.rootdir") ? "/" : "";

    /* parse instance name (syntax: [locuser=]user@host[!port]) */
    locuser = locuser_nodom = 0;
    userhost = p;
    port = 0;
    while (*p && '/' != *p)
    {
        if ('=' == *p)
        {
            *p = '\0';
            locuser = userhost;
            userhost = p + 1;
        }
        else if ('!' == *p)
        {
            *p = '\0';
            port = p + 1;
        }
        p++;
    }
    if (*p)
        *p++ = '\0';
    path = p;
    if (port != 0)
    {
        opt_escape(port, escaped, sizeof escaped);
        snprintf(portopt, sizeof portopt, "-oPort=%s", escaped);
    }
    else
    {
        portopt[0] = '\0';
    }
    {
        char *at;
        const char *hostpart;

        at = strrchr(userhost, '@');
        hostpart = 0 != at ? at + 1 : userhost;
        snprintf(host_for_cfg, sizeof host_for_cfg, "%s", hostpart);
        if (0 != strchr(hostpart, ':') && '[' != hostpart[0])
        {
            if (0 != at)
                snprintf(remote_userhost, sizeof remote_userhost, "%.*s@[%s]",
                    (int)(at - userhost), userhost, hostpart);
            else
                snprintf(remote_userhost, sizeof remote_userhost, "[%s]", hostpart);
        }
        else
            snprintf(remote_userhost, sizeof remote_userhost, "%s", userhost);
    }

    snprintf(remote, sizeof remote, "%s:%s%s", remote_userhost, root, path);

    /* optional local user name */
    if (0 != locuser && 3 < argc && '-' != argv[3][0])
    {
        fprintf(stderr,
            "sshfs-win: local user must be specified either in UNC or as LOCUSER argument, not both\n");
        return 1;
    }
    if (0 == locuser)
    {
        if (3 < argc && '-' != argv[3][0])
        {
            locuser = argv[3];
            optind = 4;
        }
    }
    if (0 != locuser)
    {
        /* the Cygwin runtime does not remove double quotes around args with non-ASCII chars */
        if (locuser[0] == '"')
        {
            size_t len = strlen(locuser);
            if (len >= 2 && locuser[len - 1] == '"')
            {
                locuser[len - 1] = '\0';    /* remove the trailing quote... */
                ++locuser;                  /* ...and the heading one       */
            }
        }
        /* translate backslash to '+' */
        for (p = locuser; *p; p++)
            if ('\\' == *p)
            {
                *p = '+';
                locuser_nodom = p + 1;
            }
    }

    snprintf(idmap, sizeof idmap, "-ouid=-1,gid=-1");
    if (0 != locuser)
    {
        /* get uid/gid from local user name */
        passwd = getpwnam(locuser);
        if (0 == passwd && 0 != locuser_nodom)
            passwd = getpwnam(locuser_nodom);
    }
    invoking_passwd = getpwuid(geteuid());
    if (0 == passwd)
        passwd = invoking_passwd;
    if (0 != passwd)
        snprintf(idmap, sizeof idmap, "-ouid=%d,gid=%d", passwd->pw_uid, passwd->pw_gid);

    if (push_arg(sshfs_argv, &sshfs_argc, sshfs) ||
        push_arg(sshfs_argv, &sshfs_argc, "-f") ||
        push_arg(sshfs_argv, &sshfs_argc, "-orellinks") ||
        push_arg(sshfs_argv, &sshfs_argc, "-ofstypename=SSHFS") ||
        push_arg(sshfs_argv, &sshfs_argc, "-opassword_stdin,password_stdout") ||
        push_arg(sshfs_argv, &sshfs_argc, "-oPreferredAuthentications=publickey,password,keyboard-interactive"))
    {
        fprintf(stderr, "sshfs-win: too many base options\n");
        return 1;
    }
    {
        int need = snprintf(NULL, 0, "-ossh_command=%s", windows_ssh);
        char *sshcmd = malloc((size_t)need + 1);
        if (!sshcmd)
        {
            fprintf(stderr, "sshfs-win: out of memory\n");
            return 1;
        }
        snprintf(sshcmd, (size_t)need + 1, "-ossh_command=%s", windows_ssh);
        if (push_arg(sshfs_argv, &sshfs_argc, sshcmd))
        {
            fprintf(stderr, "sshfs-win: too many base options\n");
            return 1;
        }
    }
    if (push_arg(sshfs_argv, &sshfs_argc, idmap) ||
        push_arg(sshfs_argv, &sshfs_argc, volpfx))
    {
        fprintf(stderr, "sshfs-win: too many base options\n");
        return 1;
    }
    if ('\0' != portopt[0])
    {
        if (push_arg(sshfs_argv, &sshfs_argc, portopt))
        {
            fprintf(stderr, "sshfs-win: too many base options\n");
            return 1;
        }
    }
    if (push_arg(sshfs_argv, &sshfs_argc, remote) ||
        push_arg(sshfs_argv, &sshfs_argc, argv[2]))
    {
        fprintf(stderr, "sshfs-win: too many base options\n");
        return 1;
    }

    if (0 == find_sshfs_config_path(passwd ? passwd : invoking_passwd, cfgpath, sizeof cfgpath))
    {
        parse_sshfs_config_options(cfgpath, host_for_cfg, cfgopts, &cfgcount);
        for (int i = 0; i < cfgcount; i++)
        {
            if (append_sshfs_option(sshfs_argv, &sshfs_argc, cfgopts[i].name,
                    cfgopts[i].has_value ? cfgopts[i].value : 0))
            {
                fprintf(stderr, "sshfs-win: too many options in sshfs_config\n");
                return 1;
            }
        }
    }

    while (optind < argc)
    {
        if (push_arg(sshfs_argv, &sshfs_argc, argv[optind++]))
        {
            fprintf(stderr, "sshfs-win: too many command-line options\n");
            return 1;
        }
    }

    fixenv_and_execv(sshfs, sshfs_argv);
    return 1;
}

int main(int argc, char *argv[])
{
    const char *mode = argv[1];

    if (0 != mode && 0 == strcmp("cmd", mode))
        return do_cmd(argc - 1, argv + 1);
    if (0 != mode && 0 == strcmp("svc", mode))
        return do_svc(argc - 1, argv + 1);

    usage();
    return 1;
}
