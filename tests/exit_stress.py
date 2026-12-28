# Does "lg_mr node" always end when the coordinator closes the connection at once?
#   python tests/exit_stress.py bin/lg_mr.exe SECONDS DATA_DIR   (DATA_DIR holds siem_ssh.log and siem_web.log)
import socket,subprocess,sys,time,os
exe=os.path.abspath(sys.argv[1]);T=float(sys.argv[2]);d=sys.argv[3].rstrip('/')+'/'
s=socket.socket();s.bind(('127.0.0.1',0));s.listen(4);s.settimeout(5);p=s.getsockname()[1]
t0=time.time();n=h=0
while time.time()-t0<T:
    q=subprocess.Popen([exe,'node','--coord',f'127.0.0.1:{p}','--data',d+'siem_ssh.log,'+d+'siem_web.log','--threads','32','--name','X','--port','0'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    try:
        c,_=s.accept();c.close();n+=1
        try:q.wait(3)
        except subprocess.TimeoutExpired:h+=1;q.kill()
    except socket.timeout: print('no connect',q.poll());q.kill()
print(sys.argv[1],'runs',n,'hung',h)
