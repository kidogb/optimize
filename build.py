"""Compile for the current architecture using the system toolchain."""
import os,subprocess,sys,shutil,platform
from pathlib import Path
root=Path(__file__).resolve().parent
(root/'bin').mkdir(exist_ok=True)
for name in ['reschedule','gridtri','gridchain','modrotate','lns']:
    cpp=name!='reschedule'
    src=root/'native'/(name+('.cpp' if cpp else '.c'))
    target=root/'bin'/(('lns_cap' if name=='lns' else name)+('.exe' if os.name=='nt' else ''))
    compiler='c++' if cpp else 'cc'
    if sys.platform=='darwin':
        tool=['xcrun','clang++' if cpp else 'clang']
    elif os.name=='nt':
        tool=[sys.executable,'-m','ziglang',compiler]
    else:
        tool=[compiler]
    print('Building',name,platform.machine(),flush=True)
    subprocess.run(tool+['-O3','-std=c++17' if cpp else '-std=c11',str(src),'-o',str(target)]+(['-lm'] if not cpp and sys.platform.startswith('linux') else []),check=True)
