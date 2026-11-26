from pathlib import Path
import subprocess, time, json, hashlib
root=Path('out/p9-06-hardware-control-01').resolve(); root.mkdir()
for editor, validation, active, idle in [('game',True,15,5),('media',False,60,20),('game',False,60,20)]:
    tag=f'{editor}-validation-{"on" if validation else "off"}'; path=root/tag; path.mkdir()
    exe=Path(f'out/p9-06-sdk-04/examples/{editor}-editor/Release/gui_{editor}_editor_win32.exe').resolve()
    command=[str(exe),'--soak-video' if editor=='media' else '--soak-3d',str(path/'fixture'),'--active-seconds',str(active),'--idle-seconds',str(idle),'--warmup','24']
    if validation: command.append('--validation')
    def write(name, data): (path/name).write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8',newline='\n')
    write('launch.json',{'command':command,'executable_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'scope':'diagnostic_only','validation':validation})
    print('Start',tag,flush=True); start=time.monotonic()
    with (path/'run.jsonl').open('wb') as log:
        try: result=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,timeout=active+idle+210); exit_code=result.returncode
        except subprocess.TimeoutExpired: exit_code=None
    write('process.json',{'exit_code':exit_code,'wall_seconds':time.monotonic()-start})
    print(tag,exit_code,(path/'run.jsonl').read_text(encoding='utf-8',errors='replace').splitlines()[-1],flush=True)
