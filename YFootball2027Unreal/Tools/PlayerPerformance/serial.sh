#!/bin/bash
# Wait for venue and rendering jobs. Serialize all player tasks even at the instant an editor exits.
set -euo pipefail
[[ "$#" -gt 0 ]] || exit 2
exec python3 - "$@" <<'PY'
import fcntl,os,subprocess,select,sys
from pathlib import Path
r=Path('model/studio/reports/ue_player34')
r.mkdir(exist_ok=True,parents=True)
with (r/'.review.lock').open('a') as f:
    fcntl.flock(f,fcntl.LOCK_EX)
    os.set_inheritable(f.fileno(),True)
    while True:
        jobs=subprocess.run(['pgrep','-f',r'/MacOS/(Blender|UnrealEditor|UnrealEditor-Cmd)( |$)|[U]nrealBuildTool.dll YFootball2027UnrealEditor'],stdout=subprocess.PIPE).stdout.split()
        # Do not match the command being prepared by this launcher or its parent shell.
        ids=set(map(int,jobs))-{os.getpid(),os.getppid()}
        if ids:
            procs=subprocess.run(['ps','-p',','.join(map(str,ids)),'-o','pid=,comm='],capture_output=True,text=True).stdout.splitlines()
            ids={int(t[0]) for p in procs if (t:=p.split()) and t[-1].rsplit('/',1)[-1] in ('UnrealEditor','UnrealEditor-Cmd','Blender','dotnet')}
        if not ids:break
        try:
            q=select.kqueue()
            event=select.kevent(min(ids),filter=select.KQ_FILTER_PROC,flags=select.KQ_EV_ADD|select.KQ_EV_ONESHOT,fflags=select.KQ_NOTE_EXIT)
            q.control([event],1,45)
        except OSError:pass
        finally:q.close()
    status=subprocess.run(sys.argv[1:],stdin=subprocess.DEVNULL).returncode
    sys.exit(status)
PY
