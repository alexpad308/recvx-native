#include "versions/ps2/content/baseline.h"
#include <windows.h>
#include <bcrypt.h>
#include <string.h>

int recvx_verify_us_baseline(RecvxDisc *disc, char elf_sha1[65])
{
    RecvxRange elf, cnf;
    char config[4096];
    if (!recvx_disc_find(disc, "SYSTEM.CNF", &cnf))
        return 0;
    if (cnf.size >= sizeof(config))
    {
        snprintf(disc->error, sizeof(disc->error), "SYSTEM.CNF exceeds probe limit");
        return 0;
    }
    if (!recvx_disc_read(disc, cnf, 0, config, (size_t)cnf.size))
        return 0;
    config[cnf.size] = 0;
    if (!strstr(config, "BOOT2 = cdrom0:\\SLUS_201.84;1"))
    {
        snprintf(disc->error, sizeof(disc->error), "Unsupported boot target");
        return 0;
    }
    if (!recvx_disc_find(disc, "SLUS_201.84", &elf) ||
        !recvx_hash_range(disc, elf, BCRYPT_SHA1_ALGORITHM, elf_sha1))
        return 0;
    if (strcmp(elf_sha1, "f6c26ed664c2de72627fea5323b0d6a931601e13"))
    {
        snprintf(disc->error, sizeof(disc->error), "ELF SHA-1 does not match pinned US baseline");
        return 0;
    }
    return 1;
}
