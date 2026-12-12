# Candidate B source and release mapping

The checked Git tree imports the released HOME B source archive byte for byte, except for the ZIP's internal checksum filename and the supplemental font archive Quellreferenzen/FONTS/NotoSans-v2.015.zip. The font archive exceeds GitHub's regular Git file size limit and is provided in the corresponding release-source ZIP. Its SHA-256 is 0c34df072a3fa7efbb7cbf34950e1f971a4447cffe365d3a359e2d4089b958f5. The font source tarball and notices are also in Git.

- HOME Binary B SHA-256 bfcbeb02092bd6f08581abc42740d05c3e5d6d62a2209bda04aea042721fa17a
- Manual overlay ZIP SHA-256 3fa1e52cc537dd8f239e41ce254d58aae0af00c7e0bf2c72d0d000a0d55ef00c
- Release-source ZIP SHA-256 5a6cecae87a9fd531fc0254312a2e259f6ae75b221cc6bc890e77e0a32a9f528

The manifest records the individual source members. The Git snapshot adds README and release notes in German and English, installation and license references, and the 1.0.7 roadmap addendum.
