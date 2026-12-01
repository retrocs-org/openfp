# SPDX-License-Identifier: MIT
"""Configuration checks never contact cloud services or print credentials."""
from pathlib import Path
import os,subprocess,sys,tempfile
binary=sys.argv[1]
with tempfile.TemporaryDirectory(prefix="ofp-owner-cli-") as folder:
    root=Path(folder);cfg=root/"server.cfg";owner=root/"server-owner.ini"
    def check(mode,expect,url="https://openfp.retrocs.org/api/"):
        cfg.write_text(f"public = {mode}\nowner_file = {owner}\nlisting_url = {url}\nadmin_password = private-only\ndatabase =\nlog_file =\n")
        result=subprocess.run([binary,"-c",str(cfg),"--check"],cwd=root,capture_output=True,text=True,timeout=20)
        assert (result.returncode==0)==expect,(result.returncode,result.stdout,result.stderr)
        assert "2"*64 not in result.stdout+result.stderr
        return result.stdout+result.stderr
    assert "Owner credential missing" in check("yes",False)
    check("no",True);check("code",True)
    check("no",True)
    before=set(root.iterdir())
    doctor=subprocess.run([binary,"-c",str(cfg),"--doctor"],cwd=root,capture_output=True,text=True,timeout=20)
    assert doctor.returncode==0 and 'read-only' in doctor.stdout,doctor.stdout+doctor.stderr
    assert set(root.iterdir())==before and 'private-only' not in doctor.stdout+doctor.stderr
    cfg.write_text(cfg.read_text()+'maps = '+str(root/'PRIVATE-missing-map')+'\nunknown-private-key = unused\n')
    invalid=subprocess.run([binary,'-c',str(cfg),'--doctor'],cwd=root,capture_output=True,text=True,timeout=20)
    assert invalid.returncode and 'PRIVATE' not in invalid.stdout+invalid.stderr
    assert str(root) not in invalid.stdout+invalid.stderr
    check('no',True)
    # A maintenance request drains an idle server and exits normally.
    process=subprocess.Popen([binary,"-c",str(cfg)],cwd=root,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    try:
        import time,signal
        time.sleep(.4)
        assert process.poll() is None
        process.send_signal(signal.SIGUSR1)
        output,errors=process.communicate(timeout=10)
        assert process.returncode==0 and 'shutting down' in output,(output,errors)
    finally:
        if process.poll() is None:process.kill();process.wait()

    # The rest is public play, which needs TLS (libcurl): a build without it refuses, by design.
    if "https          yes" not in check("code",True):
        print("skipped: this ofp_server has no TLS (built without libcurl)");sys.exit(77)
    owner.write_text("OFP SERVER OWNER 1\nserver="+"1"*32+"\ncredential="+"2"*64+"\nowner="+"a"*32+"\nowner_name=Owner\n");owner.chmod(0o600)
    assert "cloud_owner" in check("yes",True)
    original=owner.read_text()
    owner.write_text(original+"expires=1\n")
    assert "expired" in check("yes",False)
    check("no",True);check("code",True)
    owner.write_text(original)
    result=subprocess.run([binary,"-c",str(cfg),"--pair"],input="",cwd=root,capture_output=True,text=True,timeout=20)
    assert result.returncode!=0 and "PIN" in result.stderr and "Cloud password:" not in result.stderr
    assert owner.read_text()==original
    assert "HTTPS" in check("yes",False,"http://example.invalid/api/")
    if os.name!="nt":
        owner.chmod(0o644);assert "private" in check("yes",False)
    if os.name!="nt":
        import pty,select,signal,termios,time
        # Hidden input and terminal restoration are checked without any API call.
        for cancel in (False,True):
            master,slave=pty.openpty();initial=termios.tcgetattr(slave)
            child=subprocess.Popen([binary,"-c",str(cfg),"--pair"],cwd=root,stdin=slave,stdout=slave,stderr=slave)
            try:
                output=b"";deadline=time.monotonic()+3
                while b"Setup PIN:" not in output and time.monotonic()<deadline:
                    ready,_,_=select.select([master],[],[],.1)
                    if ready:output+=os.read(master,4096)
                assert b"Setup PIN:" in output
                assert not termios.tcgetattr(slave)[3]&termios.ECHO
                if cancel:child.send_signal(signal.SIGINT)
                else:os.write(master,b"bad\n")
                child.wait(timeout=20)
                assert child.returncode!=0
                assert termios.tcgetattr(slave)[3]&termios.ECHO == initial[3]&termios.ECHO
                assert owner.read_text()==original
            finally:
                if child.poll() is None:child.kill();child.wait()
                os.close(master);os.close(slave)
    print("Owner CLI: required for public, optional for private/code, offline checks, credential privacy and HTTPS-only public listing passed")
