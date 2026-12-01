#!/usr/bin/env python3
"""End-to-end account HTTP checks against an isolated website and disposable database."""
import base64
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import socket
import socketserver
import subprocess
import tempfile
import threading
import time
import urllib.parse

ROOT = Path(__file__).resolve().parents[1]
dsn = os.environ.get('OFP_ACCOUNT_TEST_DSN', '')
if not re.fullmatch(r'mysql:.*dbname=openfp_account_test(?:;.*)?', dsn):
    raise SystemExit('Set OFP_ACCOUNT_TEST_DSN to the disposable openfp_account_test database.')

def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]

with tempfile.TemporaryDirectory(prefix='openfp-account-http-') as directory:
    fixture = Path(directory)
    for source in (ROOT / 'public-website').rglob('*.php'):
        if source.name == 'config.inc.php':
            continue
        target = fixture / source.relative_to(ROOT / 'public-website')
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(source.read_bytes())
    config = {'db': {'dsn': dsn, 'user': os.environ.get('OFP_ACCOUNT_TEST_USER', 'root'),
                     'password': os.environ.get('OFP_ACCOUNT_TEST_PASSWORD', ''), 'create_tables': True},
              'accounts': {'require_email_verification': False},
              'smtp': {}, 'listing': {'probe': False, 'trusted_proxies': []}}
    def write_config():
        payload = base64.b64encode(json.dumps(config).encode()).decode()
        replacement = fixture / 'config.next.php'
        replacement.write_text("<?php return json_decode(base64_decode('" + payload + "'), true);")
        replacement.replace(fixture / 'config.inc.php')
    write_config()
    # Requests deliberately exercise rate limits; a previous run must not affect this run.
    subprocess.run(['php', '-r', 'require $argv[1]."/inc/accounts.php"; ofp_db()->exec("DELETE FROM account_limits"); ofp_db()->exec("DELETE FROM live"); ofp_db()->exec("DELETE FROM servers"); ofp_db()->exec("DELETE FROM hits");', str(fixture)], check=True)
    # Simulated TLS exists only in this temporary test router. Production has no such switch.
    (fixture / 'router.php').write_text("<?php $_SERVER['HTTPS']=isset($_SERVER['HTTP_X_OFP_FIXTURE_INSECURE'])?'off':'on'; return false;")
    port = free_port()
    env = dict(os.environ, OFP_RELEASE_OFFLINE='1')
    log = open(fixture / 'php.log', 'w+')
    process = subprocess.Popen(['php', '-d', 'opcache.enable=0', '-S', f'127.0.0.1:{port}', str(fixture / 'router.php')], cwd=fixture, env=env, stdout=log, stderr=log)
    try:
        for _ in range(50):
            try:
                with socket.create_connection(('127.0.0.1', port), timeout=.1): break
            except OSError: time.sleep(.05)
        fixture_ip = '127.0.0.1'
        def request(path, values=None, cookie='', insecure=False, method=None):
            connection = http.client.HTTPConnection('127.0.0.1', port, timeout=20)
            headers = {'Cookie': cookie, 'X-Forwarded-For': fixture_ip}
            if insecure: headers['X-OFP-Fixture-Insecure'] = '1'
            if values is not None: headers['Content-Type'] = 'application/x-www-form-urlencoded'
            connection.request(method or ('POST' if values is not None else 'GET'), path,
                               urllib.parse.urlencode(values) if values is not None else None, headers)
            response = connection.getresponse()
            result = response.status, dict(response.getheaders()), response.read().decode()
            connection.close()
            return result
        def database(code, *args):
            return subprocess.check_output(['php','-r','require $argv[1]."/inc/accounts.php"; $db=ofp_db(); '+code,
                                            str(fixture), *args], env=env).decode()
        def api(values, expected=200):
            status, headers, body = request('/account/api/', values)
            assert status == expected, (status, body)
            assert headers['Cache-Control'] == 'no-store'
            return dict(line.split('=', 1) for line in body.splitlines() if '=' in line)
        def csrf(body): return re.search(r'name="csrf" value="([0-9a-f]+)"', body).group(1)
        def revision(body): return re.search(r'name="revision" value="([0-9a-f]+)"', body).group(1)
        def current_revision(client=''):
            return api({'action':'profile','session':paired['session'],'client':client})['revision']
        def web_revision():
            return revision(request('/account/',cookie=cookie)[2])
        def session(headers): return headers['Set-Cookie'].split(';', 1)[0]
        def pair_server(username, secret, server_name, existing=''):
            _, headers, form=request('/account/')
            setup_cookie=session(headers)
            status, headers, body=request('/account/',{'action':'login','username':username,'password':secret,'csrf':csrf(form)},setup_cookie)
            assert status in (200,303),(status,body[:200])
            setup_cookie=session(headers)
            _, _, form=request('/account/',cookie=setup_cookie)
            values={'action':'server_pair_start','server_name':server_name,'server_id':existing,'csrf':csrf(form)}
            rejected=request('/account/',dict(values,csrf='bad'),setup_cookie)
            assert 'Reload the page' in rejected[2]
            status, _, body=request('/account/',values,setup_cookie)
            assert status==303,(status,body)
            _, _, form=request('/account/',cookie=setup_cookie)
            match=re.search(r'<code class="account-pairing-code">([0-9A-HJKMNP-TV-Z]{5}-[0-9A-HJKMNP-TV-Z]{5})</code>',form)
            assert match,form
            pin=match.group(1)
            assert pin not in request('/account/',cookie=setup_cookie)[2], 'PIN is displayed once'
            assert request('/account/api/',{'action':'server_pair','pin':pin},insecure=True)[0]==426
            attempt=os.urandom(32).hex();credential=os.urandom(32).hex()
            api({'action':'server_pair_prepare','pin':pin,'server':existing},400)
            machine=api({'action':'server_pair_prepare','pin':pin,'server':existing,'attempt':attempt,'credential_hash':hashlib.sha256(credential.encode()).hexdigest()})
            assert machine['state']=='prepared' and machine['credential']==''
            assert api({'action':'server_pair_resume','attempt':attempt})['server']==machine['server']
            assert api({'action':'server_pair_commit','attempt':attempt})['state']=='committed'
            assert api({'action':'server_pair_commit','attempt':attempt})['server']==machine['server']
            assert api({'action':'server_pair_resume','attempt':attempt})['state']=='committed'
            api({'action':'server_pair_resume','attempt':os.urandom(32).hex()},404)
            machine['credential']=credential
            probe={'action':'server_doctor','owner_server':machine['server'],'owner_token':credential}
            assert api(probe)['status']=='valid'
            if not existing:assert api(probe)['listed']=='0'
            api(dict(probe,owner_token='0'*64),403)
            assert int(machine['expires'])>time.time()+89*86400
            api({'action':'server_pair','pin':pin},400)
            return machine
        api({'action':'server_login','username':'legacy','password':'unused'},410)
        assert request('/account/api/', {'action': 'login'}, insecure=True)[0] == 426
        assert request('/account/api/')[0] == 405
        status, headers, body = request('/account/status.php')
        assert status == 200 and json.loads(body) == {'profile': None}
        assert 'no-store' in headers['Cache-Control'] and 'Set-Cookie' not in headers
        assert headers['Content-Type'].startswith('application/json')
        assert request('/account/status.php', {})[0] == 405
        assert request('/api/', {'action': 'announce', 'port': 0})[0] == 400
        name = 'Http' + os.urandom(4).hex()
        password = 'http-fixture-password-123'
        account = api({'action': 'register', 'username': name, 'email': name+'@example.invalid', 'password': password})
        assert len(account['session']) == len(account['key']) == 64
        api({'action': 'login', 'username': name, 'password': 'incorrect'}, 401)
        email = name.upper() + '@EXAMPLE.INVALID'
        by_email = api({'action': 'login', 'email': '  ' + email + '  ', 'password': password})
        assert by_email['id'] == account['id'] and by_email['key'] == account['key']
        api({'action': 'login', 'email': email, 'password': 'incorrect'}, 401)
        assert api({'action': 'login', 'username': name, 'password': password})['id'] == account['id']
        device = api({'action': 'device_start'})
        assert device['url'] == 'https://openfp.retrocs.org/account/pin'
        assert api({'action': 'device_poll', 'device': device['device']}, 202)['status'] == 'pending'
        status, headers, body = request('/account/pin/')
        cookie = session(headers)
        assert all(flag in headers['Set-Cookie'].lower() for flag in ['secure', 'httponly', 'samesite=lax'])
        assert 'Password recovery is disabled.' in body
        bad = request('/account/pin/', {'action': 'login', 'csrf': 'bad', 'pin': device['pin'], 'username': name, 'password': password}, cookie)[2]
        assert 'Reload the page' in bad
        status, headers, body = request('/account/pin/', {'action': 'login', 'csrf': csrf(body), 'pin': device['pin'], 'username': name, 'password': password}, cookie)
        assert 'Apple TV connected' in body
        assert session(headers) != cookie  # successful login rotates the browser session
        cookie = session(headers)
        status, headers, identity = request('/account/status.php', cookie=cookie)
        assert status == 200 and json.loads(identity) == {'profile': {'username': name, 'avatar': 0, 'pending':0}}
        assert 'no-store' in headers['Cache-Control']
        assert json.loads(request('/account/status.php', cookie=cookie, insecure=True)[2]) == {'profile': None}
        paired = api({'action': 'device_poll', 'device': device['device']})
        assert paired['id'] == account['id'] and paired['key'] == account['key']
        api({'action': 'device_poll', 'device': device['device']}, 202)
        assert 'was already used' in request('/account/pin/', {'action': 'pair', 'csrf': csrf(body), 'pin': device['pin']}, cookie)[2]
        # Session management must revoke game access without signing out this browser.
        mac = api({'action':'login','username':name,'password':password,'client':'macos'})
        _, _, devices = request('/account/',cookie=cookie)
        assert 'Signed-in devices' in devices and 'macOS' in devices and 'This browser' in devices
        assert mac['session'] not in devices and account['session'] not in devices
        if os.environ.get('OFP_ACCOUNT_PREVIEW_DIR'):
            import shutil
            preview=Path(os.environ['OFP_ACCOUNT_PREVIEW_DIR']);preview.mkdir(exist_ok=True)
            shutil.copytree(ROOT/'public-website/assets',preview/'assets',dirs_exist_ok=True)
            (preview/'index.html').write_text(devices.replace('/assets/', 'assets/'))
        mac_id = re.search(r'<td>macOS</td>.*?name="session_id" value="([a-f0-9]{32})"',devices,re.S).group(1)
        rejected = request('/account/',{'action':'revoke_session','session_id':mac_id,'csrf':'bad'},cookie)[2]
        assert 'Reload the page' in rejected
        api({'action':'profile','session':mac['session']})
        response=request('/account/',{'action':'revoke_session','session_id':mac_id,'csrf':csrf(devices)},cookie)
        assert response[0]==303
        api({'action':'profile','session':mac['session']},401)
        assert json.loads(request('/account/status.php',cookie=cookie)[2])['profile']['username']==name
        sid = '02' * 16
        verifier = hashlib.sha256(bytes.fromhex(account['key']) + bytes.fromhex(sid)).digest()
        kid = hashlib.sha256(verifier).hexdigest()[:32]
        machine=pair_server(name,password,'HTTP owned server')
        machine_fields={'owner_server':machine['server'],'owner_token':machine['credential'],'server_id':sid}
        assert api(dict(machine_fields,action='server_bind'))['owner']==account['id']
        if os.environ.get('OFP_TEST_MATCH'):
            config['site']={'ofp_match':os.environ['OFP_TEST_MATCH']};write_config()
            _,_,map_form=request('/account/maps/',cookie=cookie)
            map_text=(ROOT/'data/maps/ctf-two-dunes.ofpmap').read_text().replace('name=Two Dunes','name=Owned HTTP fixture '+os.urandom(3).hex())
            publication={'csrf':csrf(map_form),'map':map_text,'series':'0','expected':'0','note':'First <script>note</script>'}
            assert request('/account/maps/',dict(publication,csrf='bad'),cookie)[0]==400
            assert 'Sign in' in request('/account/maps/')[2]
            status,headers,_=request('/account/maps/',publication,cookie);assert status==303,(status,headers)
            map_id=int(headers['Location'].split('=')[-1]);detail=request(headers['Location'])[2]
            assert 'First &lt;script&gt;note&lt;/script&gt;' in detail and '<script>note</script>' not in detail
            if os.environ.get('OFP_ACCOUNT_PREVIEW_DIR'):
                preview=Path(os.environ['OFP_ACCOUNT_PREVIEW_DIR']);(preview/'map.html').write_text(detail.replace('/assets/','assets/'));(preview/'map-publish.html').write_text(map_form.replace('/assets/','assets/'))
            original=request('/api/?action=map&id='+str(map_id))[2]
            series_id=int(database('$q=$db->prepare("SELECT series_id FROM map_versions WHERE map_id=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',str(map_id)))
            newer=dict(publication,map=map_text.replace('name=Owned','name=Revised'),series=str(series_id),expected=str(map_id),note='Updated')
            assert request('/account/maps/',newer,cookie)[0]==303
            assert request('/account/maps/',newer,cookie)[0]==303
            assert request('/account/maps/',dict(newer,map=map_text.replace('name=Owned','name=Conflicting')),cookie)[0]==400
            assert request('/api/?action=map&id='+str(map_id))[2]==original
            native_map=api({'action':'map_publish','session':paired['session'],'map':map_text.replace('name=Owned','name=Native'),'series':'0','expected':'0'})
            assert api({'action':'map_publish','session':paired['session'],'map':map_text.replace('name=Owned','name=Native'),'series':'0','expected':'0'})==native_map
            native_revision=api({'action':'map_publish','session':paired['session'],'map':map_text.replace('name=Owned','name=Native revised'),'series':native_map['series'],'expected':native_map['id']})
            assert int(native_revision['revision'])==2
            assert api({'action':'map_publish','session':paired['session'],'map':map_text.replace('name=Owned','name=Native revised'),'series':native_map['series'],'expected':native_map['id']})==native_revision
            api({'action':'map_publish','session':paired['session'],'map':map_text,'series':native_map['series'],'expected':native_map['id']},409)
            api({'action':'map_publish','session':'0'*64,'map':map_text,'series':'0','expected':'0'},401)
            details=json.loads(request('/api/?action=maps&ids='+native_map['id'])[2])['maps'][0]
            assert int(details['series_id'])==int(native_map['series']) and int(details['latest_id'])==int(native_revision['id']) and int(details['latest_revision'])==2 and details['verified_creator']

        # Private draft API remains outside the public map namespace.
        draft_id=os.urandom(16).hex();draft_text='OFPMAP 1\nname=Private HTTP draft\ntiles\n....\nend\n'
        private=api({'action':'library_save','session':paired['session'],'id':draft_id,'expected':'0','map':draft_text})
        assert private['revision']=='1'
        assert request('/account/api/',{'action':'library_get','session':paired['session'],'id':draft_id,'expected':'1'})[2]==draft_text
        api({'action':'library_get','session':'0'*64,'id':draft_id},401)
        private2=api({'action':'library_save','session':paired['session'],'id':draft_id,'expected':'1','map':draft_text+'# edit\n'})
        assert private2['revision']=='2'
        api({'action':'library_save','session':paired['session'],'id':draft_id,'expected':'1','map':draft_text},409)
        assert api({'action':'library_favorite','session':paired['session'],'service':'https://openfp.retrocs.org/api/','map_id':'7','favorite':'1'})['favorites']=='7'
        _,_,private_page=request('/account/library/',cookie=cookie)
        assert 'Private HTTP draft' in private_page and draft_id in private_page
        assert request('/account/library/?download='+draft_id,cookie=cookie)[2]==draft_text+'# edit\n'
        assert request('/account/library/?download='+draft_id)[0]==302
        assert request('/account/library/',{'action':'delete','csrf':'bad','id':draft_id,'revision':'2'},cookie)[0]==400
        assert request('/account/library/',{'action':'delete','csrf':csrf(private_page),'id':draft_id,'revision':'2'},cookie)[0]==200
        assert api({'action':'library','session':paired['session']})['draft_count']=='0'
        print('private library HTTP: authenticated raw downloads, conflict status, favorites, cookie isolation and CSRF passed')
        binding = {**machine_fields, 'server': 'owned', 'server_id': sid, 'nonce': '123456789abcdef0', 'key_id': kid}
        ticket = api(dict(binding, action='ticket', session=paired['session']))['ticket']
        api(dict(binding, action='verify', nonce='0'*16, ticket=ticket), 403)
        assert api(dict(binding, action='verify', ticket=ticket))['id'] == account['id']
        api(dict(binding, action='verify', ticket=ticket), 403)
        # Browser and game settings use the same account, protected by CSRF/session credentials.
        assert api({'action':'profile','session':paired['session']})['preferences'] == '0'
        api({'action':'profile_save','session':'0'*64,'favorite_tank':3,'avatar':9,'steering':1},401)
        api({'action':'profile_save','session':paired['session'],'revision':current_revision(),'favorite_tank':4,'avatar':9,'steering':1},400)
        api({'action':'profile_save','session':paired['session'],'revision':current_revision(),'favorite_tank':3,'avatar':9,'steering':1})
        remote = api({'action':'profile','session':paired['session']})
        assert remote['favorite_tank']=='3' and remote['avatar']=='9' and remote['steering']=='1'
        _, _, settings = request('/account/',cookie=cookie)
        assert all(label in settings for label in ['Player settings','Favorite tank','Avatar','Changes save automatically.','Delete account','tank-picker','Previous tank','Rescue capacity','Damage','Rate of fire','4.2/s','1.5/s'])
        assert '<h3>Steering</h3>' not in settings and 'name="steering"' not in settings
        assert 'data-account-link' in settings
        assert json.loads(request('/account/status.php', cookie=cookie)[2]) == {'profile': {'username': name, 'avatar': 9, 'pending':0}}
        _, _, denied = request('/account/',{'action':'profile_save','csrf':'bad','favorite_tank':0,'avatar':0,'steering':0},cookie)
        assert 'Reload the page' in denied
        status, headers, _ = request('/account/',{'action':'profile_save','csrf':csrf(settings),'revision':web_revision(),'favorite_tank':2,'avatar':5,'steering':0},cookie)
        assert status==303 and headers['Location']=='/account/'
        remote=api({'action':'login','username':name,'password':password})
        assert remote['favorite_tank']=='2' and remote['avatar']=='5' and remote['steering']=='1'
        # Autosaves return JSON, preserve client steering and do not consume the login limiter.
        status, _, saved = request('/account/', {'action':'profile_save','format':'json','csrf':csrf(settings),'revision':web_revision(),'favorite_tank':1,'avatar':2,'username':'Hacked'},cookie)
        assert status==200 and json.loads(saved)['status']=='saved' and re.fullmatch('[0-9a-f]{64}',json.loads(saved)['revision'])
        assert json.loads(request('/account/status.php', cookie=cookie)[2]) == {'profile': {'username': name, 'avatar': 2, 'pending':0}}
        status, _, denied = request('/account/', {'action':'profile_save','format':'json','csrf':'bad','favorite_tank':0,'avatar':0},cookie)
        assert status==403 and 'error' in json.loads(denied)
        status, _, denied = request('/account/', {'action':'profile_save','format':'json','csrf':csrf(settings),'revision':web_revision(),'favorite_tank':9,'avatar':0},cookie)
        assert status==400 and 'error' in json.loads(denied)
        for i in range(22):
            status, _, saved = request('/account/', {'action':'profile_save','format':'json','csrf':csrf(settings),'revision':web_revision(),'favorite_tank':2,'avatar':5},cookie)
            assert status==200, saved
        unchanged=api({'action':'profile','session':paired['session']})
        assert unchanged['username']==name and unchanged['steering']=='1'
        api({'action':'profile_save','session':paired['session'],'revision':current_revision('macos'),'favorite_tank':2,'avatar':5,'steering':0,'client':'macos'})
        api({'action':'profile_save','session':paired['session'],'revision':current_revision('amigaos'),'favorite_tank':2,'avatar':5,'steering':1,'client':'amigaos'})
        assert api({'action':'profile','session':paired['session'],'client':'macos'})['steering']=='0'
        assert api({'action':'login','username':name,'password':password,'client':'amigaos'})['steering']=='1'
        assert api({'action':'profile','session':paired['session'],'client':'windows'})['steering_saved']=='0'
        api({'action':'profile','session':paired['session'],'client':'unknown'},400)
        stale = current_revision()
        changed = api({'action':'profile_save','session':paired['session'],'revision':stale,'favorite_tank':1,'avatar':3})
        assert changed['revision'] != stale
        api({'action':'profile_save','session':paired['session'],'revision':stale,'favorite_tank':0,'avatar':0},409)
        api({'action':'profile_save','session':paired['session'],'favorite_tank':0,'avatar':0},409)
        assert api({'action':'profile','session':paired['session']})['avatar']=='3'
        retry = api({'action':'profile_save','session':paired['session'],'revision':stale,'favorite_tank':1,'avatar':3})
        assert retry['revision']==changed['revision']
        status, _, conflict = request('/account/', {'action':'profile_save','format':'json','csrf':csrf(settings),'revision':stale,'favorite_tank':0,'avatar':0},cookie)
        assert status==409 and 'error' in json.loads(conflict)
        current = json.loads(conflict)['current']
        assert current['favorite_tank']==1 and current['avatar']==3 and re.fullmatch('[0-9a-f]{64}',current['revision'])
        assert not {'email','username','session','key','password_hash'}.intersection(current)
        assert 'data-profile-choice="cloud"' in settings and 'data-profile-choice="local"' in settings

        api({'action': 'logout', 'session': paired['session']})
        api(dict(binding, action='ticket', session=paired['session']), 401)
        delivered = []
        class SMTP(socketserver.StreamRequestHandler):
            def handle(self):
                self.wfile.write(b'220 fixture SMTP\r\n')
                while line := self.rfile.readline():
                    command = line.split(b' ', 1)[0].strip().upper()
                    if command == b'EHLO': self.wfile.write(b'250 fixture\r\n')
                    elif command in [b'MAIL', b'RCPT']: self.wfile.write(b'250 ok\r\n')
                    elif command == b'DATA':
                        self.wfile.write(b'354 message\r\n')
                        data = b''
                        while (part := self.rfile.readline()) not in [b'.\r\n', b'']:
                            data += part
                        delivered.append(data.decode())
                        self.wfile.write(b'250 accepted\r\n')
                    elif command == b'QUIT': break
                    else: self.wfile.write(b'500 unsupported\r\n')
        with socketserver.TCPServer(('127.0.0.1', 0), SMTP) as smtp:
            smtp.timeout = 10
            mail_thread = threading.Thread(target=smtp.serve_forever, daemon=True)
            mail_thread.start()
            config['smtp'] = {'host': '127.0.0.1', 'port': smtp.server_address[1], 'encryption': 'none',
                              'from': 'fixture@example.invalid', 'ehlo': 'localhost'}
            write_config()
            _, headers, body = request('/account/?mode=recover', cookie=cookie)
            assert 'Send recovery link' in body, body
            _, _, body = request('/account/?mode=recover', {'action': 'recover', 'csrf': csrf(body), 'email': name+'@example.invalid'}, cookie)
            assert len(delivered) == 1
            assert 'a recovery link will be sent' in body
            reset = re.search(r'/account/\?reset=([0-9a-f]{64})', delivered[0]).group(1)
            _, _, body = request('/account/?reset='+reset, cookie=cookie)
            _, _, body = request('/account/', {'action': 'reset', 'csrf': csrf(body), 'reset_token': reset, 'password': 'new-http-fixture-password'}, cookie)
            assert 'Password changed' in body
            assert json.loads(request('/account/status.php', cookie=cookie)[2]) == {'profile': None}
            api({'action': 'login', 'username': name, 'password': password}, 401)
            api({'action': 'login', 'username': name, 'password': 'new-http-fixture-password'})
            api(dict(binding, action='ticket', session=account['session']), 401)
            # New accounts need email activation by default. The form must show server-side
            # validation errors instead of silently failing browser minlength validation.
            config['accounts'].pop('require_email_verification')
            config['listing']['trusted_proxies'] = ['127.0.0.1']
            fixture_ip = '203.0.113.10'
            write_config()
            _, headers, body = request('/account/?mode=register')
            browser = session(headers)
            assert 'novalidate' in body and 'minlength="12"' in body and 'At least 12 characters' in body
            short_name = 'Short' + os.urandom(3).hex()
            short_email = short_name+'@example.invalid'
            _, _, body = request('/account/?mode=register', {'action':'register', 'csrf':csrf(body),
                                    'username':short_name, 'email':short_email, 'password':'test'}, browser)
            assert 'role="alert"' in body and 'Use at least 12 characters' in body
            assert f'value="{short_name}"' in body and f'value="{short_email}"' in body
            assert 'value="test"' not in body
            config['accounts']['password_min_length'] = 4
            write_config()
            _, _, body = request('/account/?mode=register', {'action':'register', 'csrf':csrf(body),
                                    'username':short_name, 'email':short_email, 'password':'test'}, browser)
            assert 'Account created. Check your email' in body and 'Resend activation email' in body
            assert 'Signed in as' not in body and len(delivered) == 2
            pending_name = 'Wait' + os.urandom(4).hex()
            pending_email = pending_name+'@example.invalid'
            pending = api({'action':'register', 'username':pending_name, 'email':pending_email, 'password':'test'}, 202)
            assert pending['status'] == 'verification_required' and not any(k in pending for k in ['id','key','session'])
            assert len(delivered) == 3
            api({'action':'login', 'username':pending_name, 'password':'test'}, 400)
            _, _, body = request('/account/pin/', cookie=browser)
            _, _, denied = request('/account/pin/', {'action':'login', 'csrf':csrf(body), 'pin':device['pin'],
                                    'username':pending_name, 'password':'test'}, browser)
            assert 'Activate your account using the email link' in denied and 'Apple TV connected' not in denied
            activation = re.search(r'/account/\?verify=([0-9a-f]{64})', delivered[-1]).group(1)
            # Insecure and HEAD requests must not consume a valid emailed token.
            _, _, bad = request('/account/?verify='+activation, cookie=browser, insecure=True)
            assert 'Use HTTPS to confirm your email' in bad and 'Signed in as' not in bad
            assert request('/account/?verify='+activation, cookie=browser, method='HEAD')[0] == 200
            api({'action':'login', 'username':pending_name, 'password':'test'}, 400)
            assert database('$q=$db->prepare("SELECT v.token_hash FROM account_verifications v JOIN accounts a ON a.id=v.account_id WHERE a.username=?"); $q->execute([$argv[2]]); echo $q->fetchColumn();', pending_name) == hashlib.sha256(activation.encode()).hexdigest()
            database('$q=$db->prepare("UPDATE account_verifications v JOIN accounts a ON a.id=v.account_id SET v.expires=1 WHERE a.username=?"); $q->execute([$argv[2]]);', pending_name)
            _, _, expired = request('/account/?verify='+activation, cookie=browser)
            assert 'activation link has expired' in expired, re.findall(r'<p[^>]*role="alert"[^>]*>(.*?)</p>', expired)
            assert 'Signed in as' not in expired
            _, _, body = request('/account/?mode=activation', cookie=browser)
            _, _, body = request('/account/?mode=activation', {'action':'resend','csrf':csrf(body),'email':pending_email}, browser)
            assert len(delivered) == 3  # one email per account per minute
            database('$q=$db->prepare("SELECT id FROM accounts WHERE username=?"); $q->execute([$argv[2]]); $id=$q->fetchColumn(); $db->prepare("UPDATE account_limits SET started=1 WHERE bucket=?")->execute([hash("sha256","activation:".$id)]);', pending_name)
            _, _, body = request('/account/?mode=activation', {'action':'resend','csrf':csrf(body),'email':pending_email}, browser)
            assert len(delivered) == 4
            replacement = re.search(r'/account/\?verify=([0-9a-f]{64})', delivered[-1]).group(1)
            assert replacement != activation
            _, _, bad = request('/account/?verify='+activation, cookie=browser)
            assert 'activation link has expired' in bad
            assert 'Signed in as' not in bad
            _, _, bad = request('/account/', {'action':'activate','csrf':'wrong','verification_token':replacement}, browser)
            assert 'Reload the page' in bad
            assert 'Signed in as' not in bad
            old_csrf = csrf(body)
            status, headers, _ = request('/account/?verify='+replacement, cookie=browser)
            assert status == 303 and headers['Location'] == '/account/'
            signed_browser = session(headers)
            assert signed_browser != browser
            assert all(flag in headers['Set-Cookie'].lower() for flag in ['secure', 'httponly', 'samesite=lax'])
            _, _, body = request('/account/', cookie=signed_browser)
            assert 'Email confirmed. Your account is active and you are signed in.' in body
            assert 'Your cloud profile' in body and f'Signed in as <strong>{pending_name}</strong>' in body
            assert 'verification_token' not in body and 'Permanently delete account' in body
            assert body.count('name="password"') == 1  # deletion confirmation, never a sign-in form
            assert csrf(body) != old_csrf
            _, _, body = request('/account/', cookie=signed_browser)
            assert f'Signed in as <strong>{pending_name}</strong>' in body  # session persists on refresh
            _, headers, anonymous = request('/account/', cookie=browser)
            assert 'Signed in as' not in anonymous  # previous session cannot inherit the login
            browser = session(headers)
            active = api({'action':'login','username':pending_name,'password':'test'})
            assert len(active['session']) == 64
            _, _, body = request('/account/?verify='+replacement, cookie=browser)
            assert 'activation link has expired' in body
            assert 'Signed in as' not in body  # a used token cannot create another authenticated session
            # Browser account controls: new email needs proof, username stays fixed, password revokes access.
            fixture_ip='203.0.113.12'
            manage_name='Edit'+os.urandom(3).hex()
            managed=api({'action':'register','username':manage_name,'email':manage_name+'@example.invalid','password':'test'},202)
            activate=re.search(r'/account/\?verify=([0-9a-f]{64})',delivered[-1]).group(1)
            # Verification signs in to the account from the link, even if another account is open.
            status, mh, _=request('/account/?verify='+activate,cookie=signed_browser)
            assert status==303 and mh['Location']=='/account/'
            mc=session(mh)
            assert mc!=signed_browser
            _, _, mb=request('/account/',cookie=mc)
            active_managed=api({'action':'login','username':manage_name,'password':'test'})
            second_browser=request('/account/')
            sc=session(second_browser[1])
            _, sh, _=request('/account/',{'action':'login','csrf':csrf(second_browser[2]),'username':manage_name,'password':'test'},sc)
            sc=session(sh)
            new_email=manage_name+'-new@example.invalid'
            changes={'action':'change_email','csrf':csrf(mb),'current_password':'test','new_email':new_email,'username':'RenameAttempt'}
            status, _, bad=request('/account/',dict(changes,csrf='bad'),mc)
            assert 'Reload the page' in bad
            status, _, bad=request('/account/',dict(changes,current_password='wrong'),mc)
            assert 'Enter your current password' in bad
            before=len(delivered)
            status, _, _=request('/account/',changes,mc)
            assert status==303 and len(delivered)==before+1
            email_link=re.search(r'/account/\?confirm_email=([0-9a-f]{64})',delivered[-1]).group(1)
            assert database('$q=$db->prepare("SELECT email FROM accounts WHERE username=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',manage_name)==manage_name.lower()+'@example.invalid'
            assert database('$q=$db->prepare("SELECT token_hash FROM account_email_changes WHERE account_id=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',active_managed['id'])==hashlib.sha256(email_link.encode()).hexdigest()
            # Opening the email-change link confirms and signs in without an existing browser session.
            assert request('/account/?confirm_email='+email_link,method='HEAD')[0]==200
            _, _, bad=request('/account/?confirm_email='+email_link,insecure=True)
            assert 'Use HTTPS to confirm your email' in bad
            assert database('$q=$db->prepare("SELECT email FROM accounts WHERE username=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',manage_name)==manage_name.lower()+'@example.invalid'
            status, mh, _=request('/account/?confirm_email='+email_link)
            assert status==303 and mh['Location']=='/account/'
            mc=session(mh)
            _, _, mb=request('/account/',cookie=mc)
            assert 'Your new email address is confirmed and you are signed in.' in mb
            assert f'Signed in as <strong>{manage_name}</strong>' in mb
            assert database('$q=$db->prepare("SELECT email FROM accounts WHERE username=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',manage_name)==new_email.lower()
            _, _, bad=request('/account/?confirm_email='+email_link)
            assert 'link has expired or was already used' in bad and 'Signed in as' not in bad
            assert api({'action':'profile','session':active_managed['session']})['username']==manage_name
            # Permit another request, cancel it, and prove its token cannot change the email.
            database('$db->exec("DELETE FROM account_limits");')
            _, _, mb=request('/account/',cookie=mc)
            request('/account/',dict(changes,csrf=csrf(mb),new_email=manage_name+'-cancel@example.invalid'),mc)
            cancelled=re.search(r'/account/\?confirm_email=([0-9a-f]{64})',delivered[-1]).group(1)
            request('/account/',{'action':'cancel_email','csrf':csrf(mb)},mc)
            _, _, bad=request('/account/?confirm_email='+cancelled,cookie=mc)
            assert 'link has expired' in bad
            password_change={'action':'change_password','csrf':csrf(mb),'current_password':'test','new_password':'replacement-pass','confirm_password':'other'}
            assert 'do not match' in request('/account/',password_change,mc)[2]
            password_change['confirm_password']='replacement-pass'
            assert 'current password' in request('/account/',dict(password_change,current_password='wrong'),mc)[2]
            status, mh, _=request('/account/',password_change,mc)
            assert status==303 and session(mh)!=mc
            mc=session(mh)
            _, _, mb=request('/account/',cookie=mc)
            assert 'Password changed. You are still signed in here' in mb
            assert f'Signed in as <strong>{manage_name}</strong>' in mb
            assert 'Signed in as' not in request('/account/',cookie=sc)[2]
            api({'action':'profile','session':active_managed['session']},401)
            api({'action':'login','username':manage_name,'password':'test'},401)
            assert api({'action':'login','username':manage_name,'password':'replacement-pass'})['id']==active_managed['id']
            # Email edits cannot silently skip confirmation when registration activation is disabled.
            config['accounts']['require_email_verification']=False
            write_config()
            database('$db->exec("DELETE FROM account_limits");')
            request('/account/',dict(changes,csrf=csrf(mb),current_password='replacement-pass',new_email=manage_name+'-off@example.invalid'),mc)
            _, _, mb=request('/account/',cookie=mc)
            assert 'Waiting for confirmation' in mb
            assert database('$q=$db->prepare("SELECT email FROM accounts WHERE username=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',manage_name)==new_email.lower()
            config['accounts'].pop('require_email_verification')
            write_config()
            # No SMTP bypass: enabling activation without mail blocks registration clearly.
            config['smtp'] = {}
            write_config()
            unavailable = api({'action':'register','username':'NoMail'+os.urandom(2).hex(),
                               'email':'nomail'+os.urandom(3).hex()+'@example.invalid','password':'test'}, 400)
            assert 'email activation needs the site mail service' in unavailable['error'], unavailable
            # Disabling activation permits immediate sign-in, including accounts still pending.
            config['accounts']['require_email_verification'] = False
            fixture_ip = '203.0.113.11'
            write_config()
            api({'action':'login','username':short_name,'password':'test'})
            immediate = api({'action':'register','username':'Now'+os.urandom(3).hex(),
                             'email':'now'+os.urandom(3).hex()+'@example.invalid','password':'test'})
            assert len(immediate['session']) == 64
            # Deletion is explicit, requires the current password, and revokes browser/client access.
            delete_name = 'Gone'+os.urandom(3).hex()
            deleted = api({'action':'register','username':delete_name,'email':delete_name+'@example.invalid','password':'test'})
            announcement={**machine_fields,'action':'announce','port':29870,
                          'name':'HTTP test server','players':1,'max_players':2,'people':delete_name,
                          'leaders':delete_name+'\t1200\t1\t1\t90'}
            check=request('/api/',announcement);assert check[0]==200,check
            replay='OFPREPLAY 2\nplayer=0 bot=0 name='+delete_name+'\n'
            report=dict(announcement,action='match',seconds=30,world='classic',goal='flag',winner='camp',
                        players='\t'.join([delete_name,'camp','1','4','90','1200','0','0','1','0',deleted['id'],'600','20','8','1','2','30','5']),replay=replay)
            # Stable delivery IDs survive response loss and daemon runtime changes.
            delivery=dict(report,action='match_delivery',event_id=os.urandom(16).hex(),ended=str(int(time.time())-60))
            before=int(database('echo $db->query("SELECT COUNT(*) FROM matches")->fetchColumn();'))
            code,_,ack=request('/api/',delivery);assert code==200,(code,ack)
            assert ack.startswith('ok delivery '+delivery['event_id']+' ')
            career_before=database('$q=$db->prepare("SELECT played FROM account_career WHERE account_id=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',account['id'])
            assert request('/api/',delivery)[2]==ack
            assert database('$q=$db->prepare("SELECT played FROM account_career WHERE account_id=?");$q->execute([$argv[2]]);echo $q->fetchColumn();',account['id'])==career_before

            assert int(database('echo $db->query("SELECT COUNT(*) FROM matches")->fetchColumn();'))==before+1
            assert request('/api/',dict(delivery,seconds=31))[0]==409
            assert request('/api/',dict(delivery,owner_token='0'*64))[0]==403
            assert request('/api/',dict(delivery,event_id=os.urandom(16).hex(),ended='1'))[0]==400
            runtime=os.urandom(16).hex()
            api({**machine_fields,'action':'server_bind','server_id':runtime})
            machine_fields['server_id']=runtime;announcement['server_id']=runtime;report['server_id']=runtime
            delivery['server_id']=runtime
            assert request('/api/',delivery)[2]==ack
            assert api({**machine_fields,'action':'server_doctor'})['listed']=='1'
            database('$q=$db->prepare("UPDATE servers SET hidden=1 WHERE cloud_server=?");$q->execute([$argv[2]]);',machine_fields['owner_server'])
            assert api({**machine_fields,'action':'server_doctor'})['listed']=='0'
            database('$q=$db->prepare("UPDATE servers SET hidden=0 WHERE cloud_server=?");$q->execute([$argv[2]]);',machine_fields['owner_server'])
            assert api({**machine_fields,'action':'server_status'})['owner']==machine['owner']
            status, _, reply=request('/api/',report)
            assert status==200,reply
            match_id=int(reply.split()[-1])
            listed=json.loads(request('/api/?action=matches')[2])['matches'];measured=next(m for m in listed if m['id']==match_id);assert measured['players'][0]['contributions']['damage']==600
            assert '40% tank accuracy' in request('/statistics/?view=matches')[2]
            assert request('/api/',dict(announcement,action='live',replay=replay))[0]==200
            _, headers, body = request('/account/')
            delete_browser=session(headers)
            _, headers, body = request('/account/',{'action':'login','csrf':csrf(body),'username':delete_name,'password':'test'},delete_browser)
            delete_browser=session(headers)
            assert 'Signed in as' in body
            _, _, denied = request('/account/',{'action':'delete_account','csrf':csrf(body),'password':'test'},delete_browser)
            assert 'Confirm that you want' in denied
            _, _, denied = request('/account/',{'action':'delete_account','csrf':'bad','password':'test','confirm_delete':'yes'},delete_browser)
            assert 'Reload the page' in denied
            _, _, denied = request('/account/',{'action':'delete_account','csrf':csrf(body),'password':'wrong','confirm_delete':'yes'},delete_browser)
            assert 'current password' in denied
            assert api({'action':'profile','session':deleted['session']})['username']==delete_name
            status, headers, _ = request('/account/',{'action':'delete_account','csrf':csrf(body),'password':'test','confirm_delete':'yes'},delete_browser)
            assert status==303 and headers['Location']=='/account/' and session(headers)!=delete_browser
            _, _, body = request('/account/',cookie=session(headers))
            assert 'personal details have been deleted' in body and 'Signed in as' not in body
            api({'action':'profile','session':deleted['session']},401)
            api({'action':'login','username':delete_name,'password':'test'},401)
            # An older browser cookie also loses access; it cannot save or restore the account.
            assert 'Signed in as' not in request('/account/',cookie=delete_browser)[2]
            _, _, scrubbed=request('/api/?action=replay&id='+str(match_id))
            assert delete_name not in scrubbed and 'DELETED_PLAYER' in scrubbed
            # Delayed reports stay anonymous, even if someone registers the old username again.
            api({'action':'register','username':delete_name,'email':'replacement'+os.urandom(3).hex()+'@example.invalid','password':'test'})
            status, _, reply=request('/api/',report)
            assert status==200,reply
            late_id=int(reply.split()[-1])
            _, _, scrubbed=request('/api/?action=replay&id='+str(late_id))
            assert delete_name not in scrubbed and 'DELETED_PLAYER' in scrubbed
            _, _, matches=request('/api/?action=matches')
            late=next(m for m in json.loads(matches)['matches'] if m['id']==late_id)
            assert late['players'][0]['name']=='Deleted player' and late['players'][0]['won']==1
            assert late['players'][0]['score']==90 and late['players'][0]['deleted']==1
            smtp.shutdown()
            mail_thread.join(timeout=10)
        # A second browser for this account must also lose its session after revoke-all.
        _, other_headers, other_form=request('/account/')
        other_cookie=session(other_headers)
        _, other_headers, _=request('/account/',{'action':'login','username':delete_name,'password':'test','csrf':csrf(other_form)},other_cookie)
        other_cookie=session(other_headers)
        # The replacement account intentionally has a new password but the same name.
        assert json.loads(request('/account/status.php',cookie=other_cookie)[2])['profile']
        _, _, other_form=request('/account/',cookie=other_cookie)
        response=request('/account/',{'action':'revoke_all','csrf':csrf(other_form)},other_cookie)
        assert response[0]==303
        assert json.loads(request('/account/status.php',cookie=other_cookie)[2])=={'profile':None}
        # Owned public servers: website delegation, scoped credentials and listing protection.
        fixture_ip='203.0.113.201'
        host_name='Host'+os.urandom(3).hex();admin_name='Admin'+os.urandom(3).hex();other_name='Other'+os.urandom(3).hex()
        host=api({'action':'register','username':host_name,'email':host_name+'@example.invalid','password':'test'})
        admin=api({'action':'register','username':admin_name,'email':admin_name+'@example.invalid','password':'test'})
        other=api({'action':'register','username':other_name,'email':other_name+'@example.invalid','password':'test'})
        owned=pair_server(host_name,'test','Owner HTTP fixture')
        runtime='87'*16;fields={'owner_server':owned['server'],'owner_token':owned['credential'],'server_id':runtime}
        api(dict(fields,action='server_status'),403)
        assert api(dict(fields,action='server_bind'))['owner']==host['id']
        api(dict(fields,action='server_status',owner_token='0'*64),403)
        api(dict(fields,action='server_status',server_id='88'*16),403)
        api({'action':'profile','session':owned['credential']},401)  # machine cannot become a player/browser
        api(dict(fields,action='server_add_admin',admin_username=other_name),400)  # or delegate
        public={**fields,'action':'announce','port':29901,'name':'Owned HTTP fixture','players':0,'max_players':8,'map':'Fixture map','version':'0.1'}
        assert request('/api/',{'action':'announce','port':29901})[0]==403
        assert request('/api/',public,insecure=True)[0]==426
        assert request('/api/',public)[0]==200
        database('$db->prepare("UPDATE owned_servers SET credential_expires=1 WHERE id=?")->execute([$argv[2]]);',owned['server'])
        api(dict(fields,action='server_status'),403)
        assert request('/api/',public)[0]==403
        database('$db->prepare("UPDATE owned_servers SET credential_expires=? WHERE id=?")->execute([$argv[3],$argv[2]]);',owned['server'],owned['expires'])
        assert request('/api/',public)[0]==200
        assert request('/api/',{'action':'announce','port':29901,'hidden':1})[0]==403
        assert request('/api/',{'action':'remove','port':29901})[0]==403
        assert request('/api/',{'action':'announce','port':29902,'hidden':1,'name':'Private code fixture'})[0]==200
        rival=pair_server(other_name,'test','Rival fixture')
        rival_fields={'owner_server':rival['server'],'owner_token':rival['credential'],'server_id':'89'*16}
        api(dict(rival_fields,action='server_bind'))
        assert request('/api/',dict(public,**rival_fields))[0]==403
        _, h, form=request('/account/');host_browser=session(h)
        _, h, _=request('/account/',{'action':'login','username':host_name,'password':'test','csrf':csrf(form)},host_browser);host_browser=session(h)
        health={'format':1,'maintenance':1,'matches':3,'match_oldest':42,'match_upload':int(time.time()),'moderation':2,'moderation_oldest':8,'cloud_contact':int(time.time()),'database_errors':0}
        assert request('/api/',dict(public,health=json.dumps(health)))[0]==200
        assert 'database_errors' not in request('/api/?action=list')[2]
        _, _, form=request('/account/',cookie=host_browser)
        assert 'My servers' in form and public['name'] in form and owned['credential'] not in form
        assert request('/account/servers.php')[0]==401
        assert request('/account/servers.php',{},host_browser)[0]==405
        status,status_headers,status_body=request('/account/servers.php',cookie=host_browser)
        assert status==200 and 'no-store' in status_headers['Cache-Control']
        server_status=next(s for s in json.loads(status_body)['servers'] if s['id']==owned['server'])
        assert json.loads(server_status['health'])['matches']==3
        assert server_status['state']=='Online' and server_status['map']=='Fixture map' and server_status['version']=='0.1'
        assert int(server_status['credential_expires'])==int(owned['expires'])
        assert owned['credential'] not in status_body and host['session'] not in status_body
        post={'action':'server_add_admin','server_id':owned['server'],'admin_username':admin_name,'csrf':'bad'}
        assert 'Reload the page' in request('/account/',post,host_browser)[2]
        assert api(dict(fields,action='server_status'))['admins']=='0'
        post['csrf']=csrf(form);assert request('/account/',post,host_browser)[0]==303
        assert api(dict(fields,action='server_status'))['admin0']==admin['id']
        if os.environ.get('OFP_ACCOUNT_PREVIEW_DIR'):
            owner_form=request('/account/',cookie=host_browser)[2]
            assert owned['credential'] not in owner_form
            (Path(os.environ['OFP_ACCOUNT_PREVIEW_DIR'])/'owner.html').write_text(owner_form.replace('/assets/','assets/'))
        _, h, form=request('/account/');admin_browser=session(h)
        _, h, _=request('/account/',{'action':'login','username':admin_name,'password':'test','csrf':csrf(form)},admin_browser);admin_browser=session(h)
        _, _, form=request('/account/',cookie=admin_browser)
        denied=request('/account/',{'action':'server_add_admin','server_id':owned['server'],'admin_username':other_name,'csrf':csrf(form)},admin_browser)[2]
        assert 'Only the server owner' in denied and api(dict(fields,action='server_status'))['admins']=='1'
        _, _, form=request('/account/',cookie=host_browser)
        assert request('/account/',{'action':'server_remove_admin','server_id':owned['server'],'admin_id':admin['id'],'csrf':csrf(form)},host_browser)[0]==303
        assert api(dict(fields,action='server_status'))['admins']=='0'
        denied=request('/account/',{'action':'server_remove_admin','server_id':owned['server'],'admin_id':host['id'],'csrf':csrf(form)},host_browser)[2]
        assert 'owner always remains' in denied
        # Machine reports are HTTPS-only, idempotent, escaped and private to the owner.
        event={**fields,'action':'server_event','event_id':'ed'*16,'event':'kick','actor':admin['id'],'target':other['id'],'reason':'<script>fixture</script>'}
        assert request('/account/api/',event,insecure=True)[0]==426
        api(event);api(event)
        assert api(dict(fields,action='server_status'))['owner']==host['id']
        history=request('/account/',cookie=host_browser)[2]
        assert history.count('Player kicked')==1 and '&lt;script&gt;fixture&lt;/script&gt;' in history
        assert 'Admin added' in history and 'Admin removed' in history
        assert 'Player kicked' not in request('/account/',cookie=admin_browser)[2]
        # Acceptance uses the recipient's browser and password, never a machine credential.
        moved=pair_server(host_name,'test','Transfer HTTP fixture')
        move_fields={'owner_server':moved['server'],'owner_token':moved['credential'],'server_id':'90'*16}
        api(dict(move_fields,action='server_bind'))
        _,_,form=request('/account/',cookie=host_browser)
        offer={'action':'server_transfer_offer','server_id':moved['server'],'transfer_username':admin_name,'current_password':'test','csrf':'bad'}
        assert 'Reload the page' in request('/account/',offer,host_browser)[2]
        offer['csrf']=csrf(form);assert request('/account/',offer,host_browser)[0]==303
        assert api(dict(move_fields,action='server_status'))['owner']==host['id']
        _,_,recipient=request('/account/',cookie=admin_browser)
        assert 'Server ownership offers' in recipient and 'Transfer HTTP fixture' in recipient
        accept={'action':'server_transfer_accept','server_id':moved['server'],'current_password':'wrong','csrf':csrf(recipient)}
        assert 'current password' in request('/account/',accept,admin_browser)[2]
        accept['current_password']='test';assert request('/account/',accept,admin_browser)[0]==303
        assert api(dict(move_fields,action='server_status'))['owner']==admin['id']
        assert moved['server'] not in request('/account/servers.php',cookie=host_browser)[2]
        assert moved['server'] in request('/account/servers.php',cookie=admin_browser)[2]
        denied=request('/account/',{'action':'server_disconnect','server_id':moved['server'],'csrf':csrf(form)},host_browser)[2]
        assert 'Only the server owner' in denied
        _,_,form=request('/account/',cookie=host_browser)
        assert request('/account/',{'action':'server_disconnect','server_id':owned['server'],'csrf':csrf(form)},host_browser)[0]==303
        api(dict(fields,action='server_status'),403)
        assert request('/api/',public)[0]==403
        new=pair_server(host_name,'test','Reconnected',owned['server'])
        assert new['server']==owned['server'] and new['credential']!=owned['credential']
        fields['owner_token']=new['credential'];api(dict(fields,action='server_bind'))
        _, _, form=request('/account/',cookie=host_browser)
        assert request('/account/',{'action':'delete_account','password':'test','confirm_delete':'yes','csrf':csrf(form)},host_browser)[0]==303
        api(dict(fields,action='server_status'),403)
        # Cloud social and exports have separate authenticated, CSRF-protected flows.
        subprocess.run(['php','-r','require $argv[1]."/inc/accounts.php"; ofp_db()->exec("DELETE FROM account_limits");',str(fixture)],check=True)
        first_name='PalA'+os.urandom(3).hex();second_name='PalB'+os.urandom(3).hex()
        first=api({'action':'register','username':first_name,'email':first_name+'@example.invalid','password':'test'})
        second=api({'action':'register','username':second_name,'email':second_name+'@example.invalid','password':'test'})
        api({'action':'social','session':'0'*64},401)
        api({'action':'friend_request','session':first['session'],'username':second_name})
        pending=api({'action':'social','session':second['session']});assert pending['requests']=='1' and pending['incoming0']=='1'
        api({'action':'friend_accept','session':first['session'],'username':second_name},400)
        api({'action':'invite','session':first['session'],'username':second_name,'server':moved['server'],'kind':'join'},400)
        def browser_login(username):
            _,h,html=request('/account/');c=session(h)
            _,h,_=request('/account/',{'action':'login','username':username,'password':'test','csrf':csrf(html)},c)
            return session(h)
        second_browser=browser_login(second_name)
        _,_,social_form=request('/account/',cookie=second_browser)
        bad=request('/account/',{'action':'friend_accept','friend_username':first_name,'csrf':'bad'},second_browser)[2];assert 'Reload the page' in bad
        assert request('/account/',{'action':'friend_accept','friend_username':first_name,'csrf':csrf(social_form)},second_browser)[0]==303
        legacy=api({'action':'profile','session':first['session']});assert 'friends' not in legacy
        synced=api({'action':'profile','session':first['session'],'friends':'1'});assert synced['friends']=='1' and synced['friend0']==second_name
        public_social={**move_fields,'action':'announce','port':29903,'name':'Social fixture','players':0,'max_players':8,'password':1}
        assert request('/api/',public_social)[0]==200
        api({'action':'invite','session':first['session'],'username':second_name,'server':moved['server'],'kind':'join'})
        received=api({'action':'social','session':second['session']});assert received['invites']=='1' and received['password0']=='1' and received['kind0']=='join'
        api({'action':'invite_dismiss','session':first['session'],'invite':received['invite0']})
        assert api({'action':'social','session':second['session']})['invites']=='1'
        api({'action':'invite_dismiss','session':second['session'],'invite':received['invite0']})
        assert api({'action':'social','session':second['session']})['invites']=='0'
        first_browser=browser_login(first_name);_,_,first_form=request('/account/',cookie=first_browser)
        bad=request('/account/',{'action':'export_account','current_password':'test','csrf':'bad'},first_browser)
        assert bad[0]==403 and 'Content-Disposition' not in bad[1]
        bad=request('/account/',{'action':'export_account','current_password':'wrong','csrf':csrf(first_form)},first_browser)
        assert 'current password' in bad[2] and 'Content-Disposition' not in bad[1]
        exported=request('/account/',{'action':'export_account','current_password':'test','csrf':csrf(first_form)},first_browser)
        assert exported[0]==200 and 'attachment;' in exported[1]['Content-Disposition'] and 'no-store' in exported[1]['Cache-Control']
        personal=json.loads(exported[2]);assert personal['account']['username']==first_name and personal['friends']==[second_name]
        assert all(secret not in exported[2] for secret in [first['key'],first['session'],owned['credential'],moved['credential']])
        assert second_name+'@example.invalid' not in exported[2] and 'password_hash' not in exported[2]
        assert request('/account/social.php')[0]==401
        assert request('/account/social.php',{},first_browser)[0]==405
        status,h,body=request('/account/social.php',cookie=first_browser);snapshot=json.loads(body)
        assert status==200 and 'no-store' in h['Cache-Control'] and 'Cloud friends' in snapshot['social']['html']
        assert first['session'] not in body and first['key'] not in body
        assert request('/account/',{'action':'friend_block','friend_username':second_name,'csrf':'bad'},first_browser)[0]==403
        blocked=api({'action':'friend_block','session':first['session'],'username':second_name,'social_extended':'1'})
        assert blocked['blocked']=='1' and blocked['blocked0']==second_name and blocked['friends']=='0' and blocked['notice']=='Player blocked.'
        api({'action':'friend_request','session':second['session'],'username':first_name},400)
        api({'action':'friend_request','session':first['session'],'username':second_name},400)
        api({'action':'friend_unblock','session':second['session'],'username':first_name})
        api({'action':'friend_request','session':second['session'],'username':first_name},400)
        assert api({'action':'social','session':second['session'],'social_extended':'1'})['blocked']=='0'
        assert request('/account/',{'action':'friend_unblock','friend_username':second_name,'csrf':csrf(first_form)},first_browser)[0]==303
        api({'action':'friend_request','session':first['session'],'username':second_name})
        status,h,body=request('/account/social.php',cookie=second_browser);assert json.loads(body)['social']['pending']==1
        assert json.loads(request('/account/status.php',cookie=second_browser)[2])['profile']['pending']==1
        api({'action':'friend_accept','session':second['session'],'username':first_name})
        assert request('/account/',{'action':'delete_account','password':'test','confirm_delete':'yes','csrf':csrf(social_form)},second_browser)[0]==303
        assert api({'action':'social','session':first['session']})['friends']=='0'
        print('social/export HTTP: mutual acceptance, contact blocks, private refresh/badges, CSRF, session isolation, legacy compatibility, protected invites, safe JSON export and deletion passed')
        print('server ownership HTTP: HTTPS-only one-time PIN pairing, expiry, scoped machine credentials, bind, owner-only delegation, live role snapshots, CSRF, protected listing, private code listing, revocation, reconnect and owner deletion passed')
        # Admin sessions are scoped separately, rotate on login and lose access on token rotation.
        config.setdefault('site',{})['admin_token']='admin-fixture-token';write_config()
        assert request('/admin/',insecure=True)[0]==426
        _,headers,admin_form=request('/admin/');admin_cookie=session(headers)
        assert 'path=/admin/' in headers['Set-Cookie'].lower() and 'samesite=strict' in headers['Set-Cookie'].lower()
        status,headers,admin_page=request('/admin/',{'login':'1','token':'admin-fixture-token','csrf':csrf(admin_form)},admin_cookie)
        assert status==200 and 'Forget a player' in admin_page
        assert session(headers)!=admin_cookie;admin_cookie=session(headers)
        config['site']['admin_token']='rotated-admin-token';write_config()
        assert 'Forget a player' not in request('/admin/',cookie=admin_cookie)[2]
        for _ in range(4):
            _,h,form=request('/admin/');c=session(h)
            assert request('/admin/',{'login':'1','token':'wrong','csrf':csrf(form)},c)[0]==401
        _,h,form=request('/admin/');assert request('/admin/',{'login':'1','token':'rotated-admin-token','csrf':csrf(form)},session(h))[0]==429
        print('admin HTTP: HTTPS, scoped cookies, rotated sessions, token revocation and rate limit across fresh sessions passed')
        print('account HTTP: autosave, immutable usernames, confirmed email replacement/cancellation, password change and session revocation; visible validation, configurable passwords, activation email/expiry/resend, one-click verification and browser sign-in, pending-account denial, optional activation, PIN pairing, tickets, password recovery, shared profile settings and confirmed account deletion passed')
    finally:
        process.terminate()
        process.wait(timeout=10)
        log.seek(0)
        errors = log.read()
        log.close()
        if 'Fatal error' in errors or 'PHP Warning' in errors:
            raise AssertionError(errors)
