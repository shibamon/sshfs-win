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
#include <sys/cygwin.h>
#include <sys/types.h>
#include <sys/wait.h>

static char *sshfs = "/usr/bin/sshfs.exe";

#define SSHFS_CFG_MAX_OPTIONS 64
#define SSHFS_CFG_OPT_LEN 512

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
        "                        sshfs.p: remote user home dir with password dialog\n"
        "                        sshfs.pr: remote root dir with password dialog\n"
        "                        sshfs.k: remote user home dir with key authentication\n"
        "                        sshfs.kr: remote root dir with key authentication\n"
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

static void remove_argv_arg(char *argv[], char *arg)
{
    int i = 0;
    while (0 != argv[i] && argv[i] != arg)
        i++;
    while (0 != argv[i])
    {
        argv[i] = argv[i + 1];
        i++;
    }
}

static int wildmatch_ci(const char *pattern, const char *text)
{
    unsigned char pc, tc;

    while ((pc = (unsigned char)*pattern) != '\0')
    {
        if ('*' == pc)
        {
            while ('*' == *pattern)
                pattern++;
            if ('\0' == *pattern)
                return 1;
            while ('\0' != *text)
            {
                if (wildmatch_ci(pattern, text))
                    return 1;
                text++;
            }
            return 0;
        }
        if ('\0' == *text)
            return 0;
        tc = (unsigned char)*text;
        if ('?' != pc && tolower(pc) != tolower(tc))
            return 0;
        pattern++;
        text++;
    }

    return '\0' == *text;
}

static int starts_with_word_ci(const char *line, const char *word)
{
    const unsigned char *p = (const unsigned char *)line;
    const unsigned char *q = (const unsigned char *)word;

    while ('\0' != *q)
    {
        if ('\0' == *p || tolower(*p) != tolower(*q))
            return 0;
        p++;
        q++;
    }

    return '\0' == *p || isspace(*p);
}

static char *trim_left(char *s)
{
    while (*s && isspace((unsigned char)*s))
        s++;
    return s;
}

static void trim_right(char *s)
{
    size_t len = strlen(s);
    while (0 < len && isspace((unsigned char)s[len - 1]))
        s[--len] = '\0';
}

static void strip_inline_comment(char *s)
{
    char *p;
    for (p = s; *p; p++)
        if ('#' == *p && (p == s || isspace((unsigned char)p[-1])))
        {
            *p = '\0';
            break;
        }
    trim_right(s);
}

static int load_sshfs_config_options(const char *host, char *options[], char option_buf[][SSHFS_CFG_OPT_LEN])
{
    char cfgpath[512], line[1024];
    const char *userprofile;
    FILE *f;
    int current_host_match = 0;
    int option_count = 0;

    userprofile = getenv("USERPROFILE");
    if (0 == userprofile || '\0' == userprofile[0] || 0 == host || '\0' == host[0])
        return 0;

    snprintf(cfgpath, sizeof cfgpath, "%s/.ssh/sshfs_config", userprofile);
    {
        char *p;
        for (p = cfgpath; *p; p++)
            if ('\\' == *p)
                *p = '/';
    }

    f = fopen(cfgpath, "r");
    if (0 == f)
        return 0;

    while (0 != fgets(line, sizeof line, f))
    {
        char *p = trim_left(line);
        trim_right(p);
        strip_inline_comment(p);
        if ('\0' == *p || '#' == *p)
            continue;

        if (starts_with_word_ci(p, "Host"))
        {
            char *token;

            p += 4;
            p = trim_left(p);
            current_host_match = 0;
            token = strtok(p, " \t");
            while (0 != token)
            {
                if (wildmatch_ci(token, host))
                    current_host_match = 1;
                token = strtok(0, " \t");
            }
            continue;
        }

        if (current_host_match && starts_with_word_ci(p, "Option"))
        {
            p += 6;
            p = trim_left(p);
            trim_right(p);
            if ('\0' == *p)
                continue;
            if (option_count >= SSHFS_CFG_MAX_OPTIONS)
            {
                fprintf(stderr, "sshfs-win: too many options in sshfs_config (max %d)\n", SSHFS_CFG_MAX_OPTIONS);
                break;
            }
            snprintf(option_buf[option_count], SSHFS_CFG_OPT_LEN, "-o%s", p);
            options[option_count] = option_buf[option_count];
            option_count++;
            options[option_count] = 0;
        }
    }

    fclose(f);
    return option_count;
}

static int can_auth_with_publickey(const char *target, const char *port)
{
    pid_t pid;
    int status;
    int devnull;

    if (0 == target || '\0' == target[0])
        return 0;

    pid = fork();
    if (-1 == pid)
        return 0;

    if (0 == pid)
    {
        char *argv[16];
        int i = 0;

        devnull = open("/dev/null", O_RDWR);
        if (-1 != devnull)
        {
            dup2(devnull, 0);
            dup2(devnull, 1);
            dup2(devnull, 2);
            close(devnull);
        }

        argv[i++] = "ssh";
        argv[i++] = "-o";
        argv[i++] = "BatchMode=yes";
        argv[i++] = "-o";
        argv[i++] = "PreferredAuthentications=publickey";
        argv[i++] = "-o";
        argv[i++] = "NumberOfPasswordPrompts=0";
        if (0 != port && '\0' != port[0])
        {
            argv[i++] = "-p";
            argv[i++] = (char *)port;
        }
        argv[i++] = (char *)target;
        argv[i++] = "exit";
        argv[i++] = 0;

        execvp("ssh", argv);
        _exit(127);
    }

    if (-1 == waitpid(pid, &status, 0))
        return 0;

    return WIFEXITED(status) && 0 == WEXITSTATUS(status);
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

static char *copy_env_entry(char *dest, size_t *offset, const char *name, const char *value)
{
    size_t name_len = strlen(name);
    size_t value_len = strlen(value);
    char *entry = dest + *offset;

    memcpy(entry, name, name_len);
    entry[name_len] = '=';
    memcpy(entry + name_len + 1, value, value_len + 1);
    *offset += name_len + value_len + 2;
    return entry;
}

static int fixenv_and_execv(const char *path, char **argv, const char *user_home)
{
    static char *default_environ[] = { "PATH=/bin", 0 };
    extern char **environ;
    const char *program_files;
    char win_ssh_dir[512], posix_ssh_dir[512];
    char **oldenv, **oldp;
    char **newenv, **newp;
    size_t len, siz, env_offset;
    int overrides = 0 != user_home ? 2 : 0;
    int res;

    oldenv = environ;
    program_files = getenv("ProgramFiles");
    posix_ssh_dir[0] = '\0';
    if (0 != program_files)
    {
        snprintf(win_ssh_dir, sizeof win_ssh_dir, "%s\\OpenSSH", program_files);
        if (-1 == cygwin_conv_path(CCP_WIN_A_TO_POSIX, win_ssh_dir,
            posix_ssh_dir, sizeof posix_ssh_dir))
            posix_ssh_dir[0] = '\0';
    }

    siz = 0;
    for (oldp = oldenv; *oldp; oldp++)
    {
        if (0 == strncmp(*oldp, "PATH=", 5))
        {
            len = strlen(*oldp + 5);
            siz += len + sizeof "PATH=";
        }
        else
        {
            len = strlen(*oldp);
            siz += len + 1;
        }
    }
    if (0 != user_home)
    {
        siz += sizeof "HOME=" - 1 + strlen(user_home) + 1;
        siz += sizeof "USERPROFILE=" - 1 + strlen(user_home) + 1;
    }
    if ('\0' != posix_ssh_dir[0])
        siz += strlen(posix_ssh_dir) + 1;
    oldp++;

    newenv = malloc((oldp - oldenv + overrides) * sizeof(char *) + siz);
    if (0 != newenv)
    {
        env_offset = (oldp - oldenv + overrides) * sizeof(char *);
        for (oldp = oldenv, newp = newenv; *oldp; oldp++, newp++)
        {
            *newp = (char *)newenv + env_offset;
            if (0 == strncmp(*oldp, "PATH=", 5))
            {
                len = strlen(*oldp + 5);
                if ('\0' != posix_ssh_dir[0])
                {
                    env_offset += snprintf(*newp, siz - env_offset, "PATH=%s:%s",
                        posix_ssh_dir, *oldp + 5);
                    env_offset++;
                }
                else
                {
                    env_offset += sizeof "PATH=" - 1 + len + 1;
                    memcpy(*newp, "PATH=", sizeof "PATH=" - 1);
                    memcpy(*newp + sizeof "PATH=" - 1, *oldp + 5, len + 1);
                }
            }
            else if (0 != user_home &&
                (0 == strncmp(*oldp, "HOME=", 5) ||
                 0 == strncmp(*oldp, "USERPROFILE=", 12)))
                newp--;
            else
            {
                len = strlen(*oldp);
                env_offset += len + 1;
                memcpy(*newp, *oldp, len + 1);
            }
        }
        if (0 != user_home)
        {
            *newp++ = copy_env_entry((char *)newenv, &env_offset, "HOME", user_home);
            *newp++ = copy_env_entry((char *)newenv, &env_offset, "USERPROFILE", user_home);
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

    fixenv_and_execv(sshfs, sshfs_argv, 0);
    return 1;
}

static int do_svc(int argc, char *argv[])
{
#define SSHFS_ARGS                      \
    "-f",                               \
    "-orellinks",                       \
    "-oumask=077",                      \
    "-ofstypename=SSHFS"

    if (3 > argc || 200 < argc)
        usage();

    struct passwd *passwd = 0, *invoking_passwd = 0;
    char idmap[64], authmeth[64 + 1024], volpfx[256], portopt[256], remote[256], remote_userhost[256], host_name[256];
    char *cfgopts[SSHFS_CFG_MAX_OPTIONS + 1] = { 0 };
    char cfgoptbuf[SSHFS_CFG_MAX_OPTIONS][SSHFS_CFG_OPT_LEN];
    char escaped[1024];
    char *cls, *locuser, *locuser_nodom, *userhost, *port, *root, *path, *p;
    int optind = 3;
    int locuser_explicit = 0;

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
            locuser_explicit = 1;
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
        snprintf(host_name, sizeof host_name, "%s", hostpart);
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

    /* get local user name */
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
            locuser_explicit = 1;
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
    if (0 != locuser && '\0' == locuser[0])
    {
        fprintf(stderr, "sshfs-win: local user must not be empty\n");
        return 1;
    }
    if (0 != locuser &&
        (0 != strchr(locuser, '@') ||
         0 != strchr(locuser, '/') ||
         0 != strchr(locuser, '!') ||
         0 != strchr(locuser, '=')))
    {
        fprintf(stderr, "sshfs-win: local user contains unsupported characters\n");
        return 1;
    }
    if (0 != locuser)
    {
        char *plus;

        for (p = locuser; *p; p++)
            if (isspace((unsigned char)*p))
            {
                fprintf(stderr, "sshfs-win: local user must not contain whitespace\n");
                return 1;
            }
        if ('+' == locuser[0] || '+' == locuser[strlen(locuser) - 1])
        {
            fprintf(stderr, "sshfs-win: local user has invalid domain separator placement\n");
            return 1;
        }
        plus = strchr(locuser, '+');
        if (0 != plus && 0 != strchr(plus + 1, '+'))
        {
            fprintf(stderr, "sshfs-win: local user has multiple domain separators\n");
            return 1;
        }
    }

    snprintf(idmap, sizeof idmap, "-ouid=-1,gid=-1");
    if (0 != locuser)
    {
        /* get uid/gid from local user name */
        passwd = getpwnam(locuser);
        if (0 == passwd && 0 != locuser_nodom)
            passwd = getpwnam(locuser_nodom);
        if (0 == passwd && locuser_explicit)
        {
            fprintf(stderr, "sshfs-win: local user '%s' was not found\n", locuser);
            return 1;
        }
    }
    invoking_passwd = getpwuid(geteuid());
    if (locuser_explicit && 0 == invoking_passwd)
    {
        fprintf(stderr, "sshfs-win: could not resolve invoking account for LOCUSER verification\n");
        return 1;
    }
    if (0 != passwd && locuser_explicit && 0 != invoking_passwd &&
        passwd->pw_uid != invoking_passwd->pw_uid)
    {
        fprintf(stderr,
            "sshfs-win: local user '%s' must match the invoking account\n",
            locuser);
        return 1;
    }
    if (0 == passwd)
        passwd = invoking_passwd;
    if (0 == passwd)
    {
        fprintf(stderr, "sshfs-win: could not resolve local uid/gid for invoking account\n");
        return 1;
    }
    if (0 != passwd)
        snprintf(idmap, sizeof idmap, "-ouid=%d,gid=%d", passwd->pw_uid, passwd->pw_gid);

    if (1 == reg_get(cls, "Credentials"))
    {
        if (can_auth_with_publickey(userhost, port))
            authmeth[0] = '\0';
        else
            snprintf(authmeth, sizeof authmeth,
                "-opassword_stdin,password_stdout,PreferredAuthentications=publickey\\,password\\,keyboard-interactive");
    }
    else
        authmeth[0] = '\0';

    load_sshfs_config_options(host_name, cfgopts, cfgoptbuf);

    char *sshfs_argv[256] =
    {
        sshfs, SSHFS_ARGS, idmap, authmeth, volpfx, portopt, remote, argv[2], 0,
    };

    if ('\0' == portopt[0])
        remove_argv_arg(sshfs_argv, portopt);
    if ('\0' == authmeth[0])
        remove_argv_arg(sshfs_argv, authmeth);
    if (0 != cfgopts[0])
        concat_argv(sshfs_argv, cfgopts);

    if (optind < argc)
        concat_argv(sshfs_argv, argv + optind);

    fixenv_and_execv(sshfs, sshfs_argv, passwd->pw_dir);
    return 1;

#undef SSHFS_ARGS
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
