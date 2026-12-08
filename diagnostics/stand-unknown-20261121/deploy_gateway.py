"""Install the already-built gateway while the active handheld reports STOP."""
import json
from pathlib import Path
import sys

sys.path.insert(0, '/home/th1rt3en/dev/forge/a1z-handover/diagnostics/dog-deployment-20261121')
from remote_io import python

CAPTURE = r'''
import json,select,socket,struct,time
s=socket.socket(socket.AF_PACKET,socket.SOCK_RAW,socket.htons(3));s.setblocking(False)
end=time.monotonic()+3;samples=[]
while time.monotonic()<end:
 if not select.select([s],[],[],.3)[0]:continue
 d=s.recv(65535)
 if len(d)<54 or d[12:14]!=b'\x08\x00':continue
 ip=d[14:];h=(ip[0]&15)*4
 if ip[9]!=6:continue
 tcp=ip[h:]
 if len(tcp)<20 or struct.unpack('!H',tcp[:2])[0]!=46000:continue
 for line in tcp[(tcp[12]>>4)*4:].splitlines():
  try:item=json.loads(line)
  except Exception:continue
  if item.get('type')=='telemetry':
   samples.append({k:item.get(k) for k in ('control_mode','sdk_connected','estopped','motion_mode','crawl_session_active','lie_down_active','action_status','error')})
print(json.dumps(samples))
'''

REMOTE = r'''
from pathlib import Path
import hashlib,json,os,subprocess,sys,time
capture=json.load(sys.stdin)['capture']
unit='duojin-l1w-remote-gateway.service'
root=Path('/home/jszr/dpilot-state-fix-20261121')
binary=root/'build/duojin_l1w_remote_gateway'
old=Path('/home/jszr/dpilot-action-results-20261121/build/duojin_l1w_remote_gateway')
dropin=Path('/home/jszr/.config/systemd/user')/(unit+'.d')/'70-dpilot-state.conf'
assert not dropin.exists()
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def current_exes():
 result={}
 for p in Path('/proc').iterdir():
  if not p.name.isdigit():continue
  try:
   target=(p/'exe').resolve()
   if target.name=='duojin_l1w_remote_gateway':result[p.name]=str(target)
  except (OSError,RuntimeError):pass
 return result
assert list(current_exes().values())==[str(old)],current_exes()
assert digest(old)=='3b0a07022c9d01d10fbfc6de11eb75429206eea5c742db63035c61113a59fadf'
for name in ('crawl_session_active','lie_down_active'):assert name.encode() in binary.read_bytes()
sdk='libmc_sdk_zsl_1w_aarch64.so'
assert digest(binary.parent/sdk)==digest(old.parent/sdk)
samples=json.loads(subprocess.check_output(['sudo','-n','python3','-c',capture],text=True,timeout=7))
assert len(samples)>=3 and all(s['sdk_connected'] and s['estopped'] and s['control_mode']==0 for s in samples),samples[-3:]
receipt={'previous_binary':str(old),'previous_sha256':digest(old),'binary':str(binary),'sha256':digest(binary),'preflight':samples[-1],'dropin':str(dropin)}
text='[Service]\nEnvironment=DUOJIN_GATEWAY_BINARY='+str(binary)+'\n'
temporary=dropin.with_suffix('.tmp');temporary.write_text(text);os.replace(temporary,dropin)
try:
 subprocess.run(['systemctl','--user','daemon-reload'],check=True,timeout=10)
 subprocess.run(['systemctl','--user','restart',unit],check=True,timeout=35)
 for _ in range(40):
  if str(binary) in current_exes().values():break
  time.sleep(.5)
 else:raise RuntimeError('new gateway process did not appear')
 receipt['running']=current_exes()
 receipt['service']=subprocess.check_output(['systemctl','--user','show',unit,'-p','ActiveState','-p','SubState','-p','NRestarts'],text=True)
 (root/'deployment-receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
 print(json.dumps(receipt,indent=2))
except BaseException:
 dropin.unlink(missing_ok=True)
 subprocess.run(['systemctl','--user','daemon-reload'],timeout=10)
 subprocess.run(['systemctl','--user','restart',unit],timeout=35)
 raise
'''

if __name__ == '__main__':
    result = python('nx', REMOTE, json.dumps({'capture': CAPTURE}).encode(), timeout=75)
    out = Path(__file__).resolve().parent
    (out / 'gateway-deployment-stdout.txt').write_bytes(result.stdout)
    (out / 'gateway-deployment-stderr.txt').write_bytes(result.stderr)
    print(result.stdout.decode())
    print(result.stderr.decode())
    raise SystemExit(result.returncode)
