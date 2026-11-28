# Patches against OpenRAC

Base: OpenRAC master commit 21c0f366ac8d2278e84050dc2f05b8f371f1a407
Branch: executive-edition

What the edition adds to OpenRAC, as one diff against the base:

     .../0004-mount-a-linked-toolchain.patch            |  43 +++++
     games/rac1/decomp-patches/README.md                |  12 ++
     games/rac1/decomp-patches/files/tools/boot_elf.py  | 120 +++++++++++++
     games/rac1/decomp-patches/files/tools/iso_patch.py | 191 +++++++++++++++++++++
     tools/shared.py                                    |   2 +-
     5 files changed, 367 insertions(+), 1 deletion(-)

Apply onto an OpenRAC checkout of master (the base or later) with:

    git -C OpenRAC apply ../rac-editions/editions/rac1-executive/patches/openrac-executive-edition.patch
