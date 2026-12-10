#!/usr/bin/env python3
"""N5 independent disposable KEM exchanges. No deploy/reset commands.
All sensitive values remain in owned mutable memory/transient memfds.
"""
import argparse,hashlib,json,os,runpy,secrets,struct,sys,time
from pathlib import Path
from n04_keys import fresh_inputs,wipe
from n05_transport import Client
from n05_crypto import Reference,ApplicationCrypto
from n05_evidence import SecretAudit

ROOT=Path(__file__).resolve().parents[1]
KEY=json.loads((ROOT/'tests/fixtures/m05.json').read_text())[0]
LAB=json.loads((ROOT/'tests/fixtures/m07.json').read_text())['lab']

def same(a,b,label):
    if len(a)!=len(b):raise ValueError(label+' length mismatch')
    different=next((i for i,(x,y) in enumerate(zip(a,b)) if x!=y),None)
    if different is not None:raise ValueError(f'{label} first differing offset {different}')

def public_file(output,name,data):
    (output/name).write_bytes(data)
    return dict(bytes=len(data),sha256=hashlib.sha256(data).hexdigest())

def message_demo(left,right,audit):
    app=ApplicationCrypto();salt=secrets.token_bytes(32);info=b'Cryptogenesis/N5/local-message/v1';nonce=secrets.token_bytes(12)
    a=app.hkdf(left,salt,info);b=app.hkdf(right,salt,info);audit.remember(a);audit.remember(b)
    try:
        message=b'Disposable Genesis interoperability message.';aad=b'N5 session local demo'
        ciphertext,tag=app.gcm(a,nonce,message,aad)
        plain=app.gcm(b,nonce,ciphertext,aad,tag);same(plain,message,'AEAD plaintext');wipe(plain)
        tag[0]^=1
        try:app.gcm(b,nonce,ciphertext,aad,tag)
        except ValueError as e:
            if str(e)!='authentication failed':raise
        else:raise ValueError('modified authentication tag accepted')
        return dict(event='MESSAGE_DEMO_PASS',kdf='OpenSSL EVP HKDF-SHA256',cipher='OpenSSL EVP AES-256-GCM',library=app.lib.OpenSSL_version(0).decode(),key_derivation='both sides independently on Debian, each from its own KEM result',encryption='Debian local harness',decryption='Debian local harness',nonce='fresh OS96-bit nonce, one message per derived key',salt='fresh public32-byte salt',context=info.decode(),plaintext_bytes=len(message),decryption_pass=True,changed_tag_rejected=True)
    finally:wipe(a);wipe(b)

def exchange(c,ref,owner,fresh,audit,output,last=False):
    began=time.monotonic();owned=[];usb={};label=owner+('-fresh' if fresh else '-deterministic')
    def keep(b,secret=False):
        owned.append(b)
        if fresh and secret:audit.remember(b)
        return b
    c.hello()
    try:
        if owner=='genesis':
            seed=keep(fresh_inputs(),True) if fresh else None
            start=time.monotonic();handle,job=c.generate(seed);generation_wall=time.monotonic()-start
            ek,t=c.download(handle,10,800);keep(ek);usb['public_download']=t
            if not fresh:same(ek,bytearray.fromhex(KEY['ek']),'Genesis actual public key800')
            m=keep(os_random32(),True) if fresh else keep(bytearray.fromhex(LAB['m']))
            # Fresh random helper below avoids slicing an unwiped64-byte seed.
            ref_start=time.monotonic();cipher,host_secret=ref.encaps(ek,m);reference_wall=time.monotonic()-ref_start;keep(cipher);keep(host_secret,True)
            public_file(output,label+'-public-ek.bin',ek);public_file(output,label+'-ciphertext.bin',cipher)
            if not fresh:same(cipher,bytearray.fromhex(LAB['c']),'reference deterministic ciphertext768')
            usb['ciphertext_upload']=c.upload(handle,12,cipher)
            start=time.monotonic();native=c.operate(handle,18);operation_wall=time.monotonic()-start
            if native['api_status']:raise ValueError('decapsulation checked API error')
            console_secret,t=c.download(handle,13,32);keep(console_secret,True);usb['secret_download']=t
            if fresh:
                c.call(5,11,1632,0,struct.pack('>I',handle),expected_status=9)
                c.call(6,11,1632,0,struct.pack('>I',handle),expected_status=9)
            else:same(console_secret,bytearray.fromhex(LAB['k']),'deterministic secret32')
        else:
            coins=keep(fresh_inputs(),True) if fresh else keep(bytearray.fromhex(KEY['d']+KEY['z']))
            start=time.monotonic();ek,dk=ref.keygen(coins);reference_keygen_wall=time.monotonic()-start;keep(ek);keep(dk)
            if fresh:audit.remember(memoryview(dk)[:768]);audit.remember(memoryview(dk)[1600:])
            if not fresh:
                same(ek,bytearray.fromhex(KEY['ek']),'reference keygen ek800');same(dk,bytearray.fromhex(KEY['dk']),'reference keygen dk1632')
            handle=int.from_bytes(c.call(19,payload=b'\1' if fresh else b'\0'),'big');job=dict(keygen_vb=None)
            usb['public_upload']=c.upload(handle,10,ek)
            m=keep(os_random32(),True) if fresh else keep(bytearray.fromhex(LAB['m']))
            usb['message_input_upload']=c.upload(handle,14,m)
            expected_cipher=expected_secret=None
            if not fresh:
                expected_cipher,expected_secret=ref.encaps(ek,m);keep(expected_cipher);keep(expected_secret)
            start=time.monotonic();native=c.operate(handle,17);operation_wall=time.monotonic()-start
            if native['api_status']:raise ValueError('encapsulation checked API error')
            cipher,t=c.download(handle,12,768);keep(cipher);usb['ciphertext_download']=t
            # Only actual downloaded cipher is fed to independent ref_dec.
            ref_start=time.monotonic();host_secret=ref.decaps(dk,cipher);reference_wall=time.monotonic()-ref_start;keep(host_secret,True)
            console_secret,t=c.download(handle,13,32);keep(console_secret,True);usb['secret_download']=t
            public_file(output,label+'-public-ek.bin',ek);public_file(output,label+'-actual-usb-ciphertext.bin',cipher)
            if not fresh:
                same(cipher,expected_cipher,'actual USB ciphertext vs independent reference768');same(cipher,bytearray.fromhex(LAB['c']),'actual USB ciphertext vs fixture768');same(console_secret,expected_secret,'reference deterministic secret32')
            generation_wall=reference_keygen_wall
        start=time.monotonic();same(console_secret,host_secret,'independently generated KEM shared secrets32');comparison=time.monotonic()-start
        if native['api_status']!=0:raise ValueError('KEM status')
        report=dict(event='EXCHANGE_PASS',label=label,key_owner=owner,fresh=fresh,public_bytes=800,ciphertext_bytes=768,secret_bytes_compared=32,first_differing_offset=None,deterministic_ciphertext_comparison=not fresh,independent_reference='mlkem-native v2.1.0 4d69d6b0358e678e3a694ea1bb8404a41770f68e',keygen_vb=job['keygen_vb'],native_kem_vb=native['kem_vb'],operation='decapsulation' if owner=='genesis' else 'encapsulation',generation_wall_seconds=generation_wall,kem_wall_seconds=operation_wall,independent_operation_seconds=reference_wall,usb_seconds=usb,host_secret_comparison_seconds=comparison,end_to_end_seconds=time.monotonic()-began,private_export_denied=fresh and owner=='genesis',status=c.status())
        c.log(report);print(json.dumps(report),flush=True)
        demo=message_demo(console_secret,host_secret,audit) if last else None
        if demo:c.log(demo);print(json.dumps(demo),flush=True)
        c.clear()
        return report,demo
    finally:
        for b in owned:wipe(b)

def os_random32():
    # Separate getrandom32 input; fresh_inputs obtains d/z in mutable storage.
    pair=fresh_inputs()
    try:return bytearray(memoryview(pair)[:32])
    finally:wipe(pair)

def negatives(c,audit):
    c.hello();handle,job=c.generate();hb=struct.pack('>I',handle)
    for kind,length in [(12,0),(12,767),(12,769)]:c.call(15,kind,length,0,hb,expected_status=6)
    cipher=bytearray.fromhex(LAB['modified_c']);assert cipher[17]==(bytearray.fromhex(LAB['c'])[17]^LAB['modified_xor'])
    c.upload(handle,12,cipher);result=c.operate(handle,18)
    if result['api_status']!=0:raise ValueError('same-length decapsulation changed response status')
    answer,_=c.download(handle,13,32)
    try:same(answer,bytearray.fromhex(LAB['modified_k']),'M7 modified ciphertext independent answer32')
    finally:wipe(answer)
    c.clear();handle=int.from_bytes(c.call(19),'big');hb=struct.pack('>I',handle)
    for kind,length in [(10,799),(10,801),(14,31),(14,33)]:c.call(15,kind,length,0,hb,expected_status=6)
    ek=bytearray.fromhex(KEY['ek']);ek[0]=1;ek[1]=(ek[1]&240)|13
    c.upload(handle,10,ek);c.upload(handle,14,bytearray(32));result=c.operate(handle,17)
    if result['api_status']!=2:raise ValueError('noncanonical key not rejected by checked API')
    c.call(5,13,32,0,hb,expected_status=6);c.clear()
    report=dict(event='NEGATIVE_PASS',invalid_lengths_rejected=7,noncanonical_coefficient=3329,noncanonical_api_status=2,modified_fixture=LAB['id'],modified_offset=17,modified_xor=128,modified_secret_bytes_compared=32,normal_decapsulation_api_status=0,normal_reply_bytes=40,internal_rejection_decision='not exposed',status=c.status())
    c.log(report);print(json.dumps(report),flush=True);return report

def main():
    p=argparse.ArgumentParser();p.add_argument('--vendor',required=True);p.add_argument('--port',required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--build',required=True);p.add_argument('--reference',type=Path,required=True);p.add_argument('--wait-package',type=Path)
    a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);audit=SecretAudit();c=Client(a.vendor,a.port,a.output,a.build);ref=Reference(a.reference.resolve())
    reports=[];hardware_ok=False
    try:
        for owner,fresh in [('genesis',False),('debian',False),('genesis',True),('debian',True)]:
            r,demo=exchange(c,ref,owner,fresh,audit,a.output,last=(owner=='debian' and fresh));reports.append(r)
        negative=negatives(c,audit);c.clear();hardware_ok=True
        audit_result=audit.scan(a.output)
        result=dict(exchanges=reports,message_demo=demo,negative=negative,secret_evidence_scan=audit_result,one_boot=True,retained_state_cleared=True)
        (a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    except Exception:
        try:c.hello();c.clear();c.log({'event':'ABORT_STATE_CLEARED'})
        except Exception:c.log({'event':'ABORT_CLEANUP_UNCONFIRMED'})
        print('N5_FAIL: inspect sanitized transcript and preserve the console state; no automatic operation retry.',flush=True)
        raise RuntimeError('N5 bench failed; secret payloads redacted') from None
    finally:c.close()
    if hardware_ok:
        print('HARDWARE_DONE: all retained state cleared; runtime client closed; Genesis may power off.',flush=True)
        if a.wait_package:
            print('WAIT_PACKAGE: no secrets retained; memory-only evidence matching tokens remain for ZIP audit.',flush=True)
            if input().strip()!='PACKAGE':raise RuntimeError('packaging command required')
            runpy.run_path(str(a.wait_package),init_globals={'SECRET_AUDIT':audit})
    return 0
if __name__=='__main__':sys.exit(main())
