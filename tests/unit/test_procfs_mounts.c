#include "fixture.h"
#include "procfs.h"

#include <string.h>

static void check_fixture(const char *path, const char *buf, size_t len, void *ud)
{
    struct pme_filesystem fs;
    uint32_t i;
    int have_root = 0;

    (void)ud;
    memset(&fs, 0, sizeof(fs));
    PME_TEST_CHECK(pme_parse_self_mounts(buf, len, &fs) == PME_OK, "%s", path);
    PME_TEST_CHECK(fs.n >= 1u, "%s: n=%u", path, fs.n);
    for (i = 0; i < fs.n; i++) {
        PME_TEST_CHECK(fs.mounts[i].device[0] != '\0', "%s: device[%u]", path, i);
        PME_TEST_CHECK(fs.mounts[i].fstype[0] != '\0', "%s: fstype[%u]", path, i);
        if (strcmp(fs.mounts[i].mountpoint, "/") == 0) {
            have_root = 1;
            PME_TEST_CHECK((fs.mounts[i].flags & PME_MOUNT_SKIPPED) == 0u,
                           "%s: root skipped", path);
        }
    }
    PME_TEST_CHECK(have_root, "%s: no / mount", path);
}

int main(void)
{

    {
        static const char t[] =
            "/dev/sda1 / ext4 rw,relatime 0 0\n"
            "proc /proc proc rw,nosuid 0 0\n"
            "host:/export /mnt/nfs nfs rw 0 0\n"
            "//srv/share /mnt/c cifs ro 0 0\n";
        struct pme_filesystem fs;
        memset(&fs, 0, sizeof(fs));
        PME_TEST_CHECK(pme_parse_self_mounts(t, sizeof(t) - 1u, &fs) == PME_OK, "valid");
        PME_TEST_CHECK(fs.n == 3u, "proc dropped, n=%u", fs.n);
        PME_TEST_CHECK(strcmp(fs.mounts[0].device, "/dev/sda1") == 0, "dev0");
        PME_TEST_CHECK(strcmp(fs.mounts[0].mountpoint, "/") == 0, "mnt0");
        PME_TEST_CHECK(strcmp(fs.mounts[0].fstype, "ext4") == 0, "fst0");
        PME_TEST_CHECK(fs.mounts[0].flags == 0u, "flags0=%u", fs.mounts[0].flags);
        PME_TEST_CHECK((fs.mounts[1].flags & PME_MOUNT_SKIPPED) != 0u, "nfs skipped");
        PME_TEST_CHECK((fs.mounts[1].flags & PME_MOUNT_RO) == 0u, "nfs rw");
        PME_TEST_CHECK(fs.mounts[2].flags == (PME_MOUNT_RO | PME_MOUNT_SKIPPED),
                       "cifs ro+skipped flags=%u", fs.mounts[2].flags);
    }

    {
        /* Docker host: pseudo lines past the cap must not push out real ones. */
        static char t[16384];
        size_t o = 0;
        int i;
        struct pme_filesystem fs;

        for (i = 0; i < 70; i++) {
            o += (size_t)snprintf(t + o, sizeof(t) - o,
                                  "overlay /var/lib/docker/overlay2/%d/merged overlay rw 0 0\n"
                                  "nsfs /run/docker/netns/%d nsfs rw 0 0\n", i, i);
        }
        o += (size_t)snprintf(t + o, sizeof(t) - o,
                              "sysfs /sys sysfs rw 0 0\n"
                              "nfsd /proc/fs/nfsd nfsd rw 0 0\n"
                              "/snap/core.snap /snap/core squashfs ro 0 0\n"
                              "tmpfs /tmp tmpfs rw 0 0\n"
                              "pool/data /srv/data zfs rw 0 0\n");
        memset(&fs, 0, sizeof(fs));
        PME_TEST_CHECK(pme_parse_self_mounts(t, o, &fs) == PME_OK, "docker");
        PME_TEST_CHECK(fs.n == 2u, "only tmpfs + zfs kept, n=%u", fs.n);
        PME_TEST_CHECK(strcmp(fs.mounts[0].fstype, "tmpfs") == 0, "tmpfs kept");
        PME_TEST_CHECK(strcmp(fs.mounts[1].mountpoint, "/srv/data") == 0, "zfs kept");
        PME_TEST_CHECK(fs.mounts[1].flags == 0u, "zfs flags=%u", fs.mounts[1].flags);
    }

    {
        static const char t[] = "proc /proc proc rw 0 0\nsysfs /sys sysfs rw 0 0\n";
        struct pme_filesystem fs;
        memset(&fs, 0, sizeof(fs));
        PME_TEST_CHECK(pme_parse_self_mounts(t, sizeof(t) - 1u, &fs) == PME_OK,
                       "only pseudo mounts is valid");
        PME_TEST_CHECK(fs.n == 0u, "n=%u", fs.n);
    }

    {
        static const char t[] =
            "server:/v /mnt/v nfs4 rw 0 0\n"
            "host /mnt/g 9p rw 0 0\n";
        struct pme_filesystem fs;
        memset(&fs, 0, sizeof(fs));
        PME_TEST_CHECK(pme_parse_self_mounts(t, sizeof(t) - 1u, &fs) == PME_OK, "ver");
        PME_TEST_CHECK(fs.n == 2u, "n=%u", fs.n);
        PME_TEST_CHECK((fs.mounts[0].flags & PME_MOUNT_SKIPPED) != 0u, "nfs4 skipped");
        PME_TEST_CHECK((fs.mounts[1].flags & PME_MOUNT_SKIPPED) != 0u, "9p skipped");
    }

    {
        static const char t[] = "/dev/sda1 /\n";
        struct pme_filesystem fs;
        PME_TEST_CHECK(pme_parse_self_mounts(t, sizeof(t) - 1u, &fs) == PME_EIO, "short");
    }

    {
        static const char t[] = "/dev/sda1 / ext4 rw";
        struct pme_filesystem fs;
        memset(&fs, 0, sizeof(fs));
        PME_TEST_CHECK(pme_parse_self_mounts(t, sizeof(t) - 1u, &fs) == PME_OK, "eof");
        PME_TEST_CHECK(fs.n == 1u && strcmp(fs.mounts[0].fstype, "ext4") == 0, "eof val");
    }

    {
        struct pme_filesystem fs;
        PME_TEST_CHECK(pme_parse_self_mounts("", 0, &fs) == PME_EIO, "empty");
    }

    PME_TEST_CHECK(pmetest_for_each_fixture("proc/self_mounts", check_fixture, NULL) >= 1,
                   "no fixtures exercised - capture.sh output missing?");
    printf("ok %s\n", __FILE__);
    return 0;
}
