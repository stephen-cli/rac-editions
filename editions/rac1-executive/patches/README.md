# Patches against OpenRAC

Base: OpenRAC master commit 9258f9a7dc4e32ebd1f912c5d09870ec9824aca4
Branch: executive-edition

What the edition adds to OpenRAC, as one diff against the base:

     .../0006-mount-a-linked-toolchain.patch            |  43 +++++
     games/rac1/decomp-patches/README.md                |  12 ++
     games/rac1/decomp-patches/files/tools/boot_elf.py  | 120 +++++++++++++
     games/rac1/decomp-patches/files/tools/iso_patch.py | 191 +++++++++++++++++++++
     tools/shared.py                                    |   2 +-
     5 files changed, 367 insertions(+), 1 deletion(-)

Apply onto an OpenRAC checkout of master (the base or later) with:

    git -C OpenRAC apply ../rac-editions/editions/rac1-executive/patches/openrac-executive-edition.patch
