from difflib import unified_diff
from pathlib import Path
import sys

import cheats
import controller


source = Path(sys.argv[1]).read_text(encoding='utf-8')
updated = controller.edit(cheats.edit(source))
patch = ''.join(unified_diff(source.splitlines(keepends=True), updated.splitlines(keepends=True),
                             'a/source/main.cpp', 'b/source/main.cpp'))
Path(__file__).with_name('dashboard-repair.patch').write_text(patch, encoding='utf-8', newline='\n')
