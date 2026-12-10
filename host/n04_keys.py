#!/usr/bin/env python3
"""N4 disposable key generation/export. Fresh seed frames never use raw logging."""
import argparse
import binascii
import ctypes
import errno
import hashlib
import json
import os
from pathlib import Path
import secrets
import signal
import struct
import subprocess
import sys
import time
from n03_link import Client, encode, decode, compare

CAPABILITIES = 0x7fe2
FIXTURES = {'ACVP-1-1': 0, 'NATIVE-Z0': 1}


def wipe(buf):
    if len(buf):
        ctypes.memset(ctypes.addressof(ctypes.c_ubyte.from_buffer(buf)), 0, len(buf))


def fresh_inputs():
    """Two distinct getrandom(32) calls into mutable storage; no immutable seed copy."""
    seed = bytearray(64)
    getrandom = ctypes.CDLL(None, use_errno=True).getrandom
    getrandom.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint]
    getrandom.restype = ctypes.c_ssize_t
    try:
        for start in (0, 32):
            done = 0
            while done < 32:
                address = ctypes.addressof(ctypes.c_ubyte.from_buffer(seed, start + done))
                n = getrandom(address, 32 - done, 0)
                if n < 0:
                    if ctypes.get_errno() == errno.EINTR:
                        continue
                    raise RuntimeError('OS random input failed')
                if n == 0:
                    raise RuntimeError('OS random input empty')
                done += n
        return seed
    except BaseException:
        wipe(seed)
        raise


def canary_inputs():
    return bytearray((b'N4-CANARY-D-ONLY' + b'N4-canary-d-tail') +
                     (b'N4-CANARY-Z-ONLY' + b'N4-canary-z-tail'))


def scan_canary(root):
    canary = canary_inputs()
    needles = []
    for start in range(0, 64, 16):
        value = bytes(canary[start:start + 16]); needles += [value, value.hex().encode(), value.hex().upper().encode()]
    matches = []
    for path in Path(root).rglob('*'):
        if path.is_file() and any(n in path.read_bytes() for n in needles):
            matches.append(str(path))
    wipe(canary)
    if matches:
        raise RuntimeError('canary artifact scan failed')
    return {'canary_artifact_matches': 0, 'sensitive_storage': 'anonymous memfds, no named files', 'scan': 'raw and upper/lower hex, all four 16-byte seed chunks'}


class KeyClient(Client):
    def transaction(self, wire, *args, **kwargs):
        if len(wire) > 4 and wire[4] == 12:
            raise ValueError('seed frames require sensitive_seed; raw logging forbidden')
        return super().transaction(wire, *args, **kwargs)

    def call(self, command, *args, **kwargs):
        if command == 12:
            raise ValueError('seed frames require sensitive_seed; raw logging forbidden')
        return super().call(command, *args, **kwargs)

    def hello(self, offer=16, vendor_timeout=8):
        fresh = secrets.randbits(32) or 1
        while fresh == self.token:
            fresh = secrets.randbits(32) or 1
        reply = self.transaction(encode(1, 1, payload=struct.pack('>IB', fresh, offer)), vendor_timeout=vendor_timeout)
        chunk, mask, maximum = struct.unpack('>BHH', reply['payload'])
        if chunk != offer or mask != CAPABILITIES or maximum != 1632:
            raise ValueError('N4 capabilities mismatch')
        self.token = fresh; self.request_id = 1; self.chunk = chunk; self.last_request = None
        if self.call(8, kind=2)['payload'].decode('ascii') != self.build:
            raise ValueError('N4 build mismatch')
        return reply

    def job_status(self, long=False):
        p = self.call(8, kind=3, vendor_timeout=30 if long else 8)['payload']
        handle, native, executed, job, policy, seeds, selftest = struct.unpack('>IIIBBBB', p)
        return dict(handle=handle, native_keygen_vb=native, keygen_executions=executed,
                    job=job, policy=policy, seed_bytes_retained=seeds, selftest=selftest)

    def generate(self, fixture=None, selftest=False):
        began = time.monotonic()
        ack = self.call(14 if selftest else 10, payload=b'' if selftest else bytes([FIXTURES[fixture]]))
        handle = struct.unpack('>I', ack['payload'])[0]
        # ACK was delivered before synchronous compute. This one poll is bounded
        # at30 vendor /35 outer seconds and is never a generate retry.
        job = self.job_status(long=True)
        if job['job'] != 4 or job['handle'] != handle or job['seed_bytes_retained']:
            raise ValueError('generation incomplete or wrong handle')
        if selftest and job['selftest'] != 1:
            raise ValueError('full-key selftest failed')
        job['generation_wall_seconds'] = time.monotonic() - began
        self.log({'event': 'SELFTEST_PASS' if selftest else 'KEYGEN_COMPLETE', 'fixture': fixture, **job})
        print(json.dumps({'event': 'SELFTEST_PASS' if selftest else 'KEYGEN_COMPLETE', 'fixture': fixture, **job}), flush=True)
        return job

    def download(self, handle, kind, length, limit=None):
        began = time.monotonic(); result = bytearray()
        handle_bytes = struct.pack('>I', handle)
        self.call(5, kind, length, 0, handle_bytes)
        for offset in range(0, length if limit is None else limit, self.chunk):
            p = self.call(6, kind, length, offset, handle_bytes)['payload']
            if len(p) != min(self.chunk, length - offset):
                raise ValueError(f'wrong chunk length at offset {offset}')
            result.extend(p)
        return bytes(result), time.monotonic() - began

    def sensitive_seed(self, seed, start):
        """No N3 transaction(), request hex, raw file, stdout/stderr or cache."""
        self.request_id += 1; self.last_request = None
        wire = bytearray(40); fds = []; began = time.monotonic()
        report = {'event': 'SEED_CHUNK', 'offset': start, 'bytes': 16, 'id': self.request_id, 'sensitive': 'redacted'}
        try:
            struct.pack_into('>2sBBBBIIBBHHH', wire, 0, b'\xc3\x5a', 1, 1, 12, 0,
                             self.request_id, self.token, 0, 16, 64, start, 0)
            wire[22:38] = memoryview(seed)[start:start + 16]
            struct.pack_into('>H', wire, 38, binascii.crc_hqx(memoryview(wire)[:38], 65535))
            for _ in range(3):
                fd = os.memfd_create('n04-transient', os.MFD_CLOEXEC)
                fds.append(fd); os.fchmod(fd, 0o600)
            view = memoryview(wire); written = 0
            while written < 40:
                count = os.write(fds[0], view[written:])
                if count <= 0:
                    raise RuntimeError('sensitive write failed')
                written += count
            paths = [f'/proc/{os.getpid()}/fd/{fd}' for fd in fds]
            if not os.path.exists(self.port) or not os.access(self.port, os.R_OK | os.W_OK):
                raise RuntimeError('sensitive endpoint unavailable')
            args = [sys.executable, str(self.vendor / 'edlink.py'), '.link', '--port', self.port,
                    'fifowr', '--file', paths[0], 'usbrd', '--len', '40', '--tout', '8000', '--file', paths[1]]
            with subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=fds[2],
                                  start_new_session=True) as process:
                try:
                    code = process.wait(timeout=12)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL); process.wait()
                    raise RuntimeError('sensitive transport timeout; no automatic retry') from None
            if code != 0:
                raise RuntimeError('sensitive transport failed; no automatic retry')
            error_size = os.fstat(fds[2]).st_size
            if error_size > 65536:
                raise RuntimeError('sensitive vendor diagnostic exceeded bound')
            diagnostic = bytearray(error_size)
            try:
                os.lseek(fds[2], 0, os.SEEK_SET)
                os.readv(fds[2], [diagnostic])
                if diagnostic.find(b'ERROR:') >= 0:
                    raise RuntimeError('sensitive vendor error; no automatic retry')
            finally:
                wipe(diagnostic)
            os.lseek(fds[1], 0, os.SEEK_SET)
            raw = bytearray(41)
            try:
                n = os.readv(fds[1], [raw])
                fields = struct.unpack_from('>2sBBBBIIBBHHH', raw)
                if n != 40 or os.fstat(fds[1]).st_size != 40:
                    raise RuntimeError('sensitive ACK length invalid')
                if fields != (b'\xc3\x5a', 1, 2, 12, 0, self.request_id, self.token, 0, 0, 64, start, 0):
                    raise RuntimeError('sensitive ACK invalid')
                if any(memoryview(raw)[22:38]) or binascii.crc_hqx(memoryview(raw)[:38], 65535) != struct.unpack_from('>H', raw, 38)[0]:
                    raise RuntimeError('sensitive ACK integrity invalid')
            finally:
                wipe(raw)
            report['result'] = 'PASS'
        except BaseException:
            report['result'] = 'FAIL'
            raise RuntimeError('sensitive seed transfer failed; inputs redacted, no automatic retry') from None
        finally:
            wipe(wire)
            for fd in fds:
                try:
                    os.lseek(fd, 0, os.SEEK_SET); os.write(fd, bytes(max(64, min(os.fstat(fd).st_size, 65536)))); os.ftruncate(fd, 0)
                finally:
                    os.close(fd)
            report['seconds'] = time.monotonic() - began
            self.log(report)

    def seed_assembly(self, seed):
        try:
            if len(seed) != 64:
                raise ValueError('two 32-byte seeds required')
            self.call(11)
            for start in range(0, 64, 16):
                self.sensitive_seed(seed, start)
        finally:
            wipe(seed)

    def save_handle(self, path, handle):
        Path(path).write_text(json.dumps(dict(token=self.token, request_id=self.request_id,
                                             chunk=self.chunk, handle=handle, build=self.build)) + '\n')


def fixture_case(c, name, fixtures, label):
    began = time.monotonic(); job = c.generate(name)
    public, public_seconds = c.download(job['handle'], 10, 800)
    private, private_seconds = c.download(job['handle'], 11, 1632)
    comparison = time.monotonic()
    expected = next(x for x in fixtures if x['id'] == name)
    for field, actual in [('ek', public), ('dk', private)]:
        try:
            compare(actual, bytes.fromhex(expected[field]))
        except ValueError as e:
            raise ValueError(f'{name} {field} {len(actual)} bytes: {e}') from None
    compare_seconds = time.monotonic() - comparison
    out = c.output / label; out.mkdir()
    (out / 'ek.bin').write_bytes(public); (out / 'dk.bin').write_bytes(private)
    report = dict(event='FIXTURE_PASS', fixture=name, label=label, public_bytes=len(public), private_bytes=len(private),
                  native_keygen_vb=job['native_keygen_vb'], generation_wall_seconds=job['generation_wall_seconds'],
                  public_transfer_seconds=public_seconds, private_transfer_seconds=private_seconds,
                  host_comparison_seconds=compare_seconds, end_to_end_seconds=time.monotonic() - began,
                  ek_sha256=hashlib.sha256(public).hexdigest(), dk_sha256=hashlib.sha256(private).hexdigest())
    c.log(report); print(json.dumps(report), flush=True)
    return public, private


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--vendor', required=True); p.add_argument('--port', required=True)
    p.add_argument('--output', required=True); p.add_argument('--build', required=True)
    p.add_argument('--state', required=True)
    p.add_argument('action', choices=['selftest', 'fixtures', 'hold', 'recover', 'canary', 'fresh'])
    a = p.parse_args(); c = KeyClient(a.vendor, a.port, a.output, a.build)
    try:
        old = json.loads(Path(a.state).read_text()) if a.action == 'recover' else None
        if old:
            c.token = old['token']
        c.hello()
        fixtures = json.loads((Path(__file__).resolve().parents[1] / 'tests/fixtures/m05.json').read_text())
        if a.action == 'selftest':
            c.generate(selftest=True); c.status()
        elif a.action == 'fixtures':
            first = fixture_case(c, 'ACVP-1-1', fixtures, 'fixture-acvp-first')
            fixture_case(c, 'NATIVE-Z0', fixtures, 'fixture-native')
            again = fixture_case(c, 'ACVP-1-1', fixtures, 'fixture-acvp-repeat')
            if first != again:
                raise ValueError('repeated ACVP fixture regeneration differs')
            c.log({'event': 'REGENERATION_PASS', 'fixture': 'ACVP-1-1', 'public_bytes': 800, 'private_bytes': 1632})
            print('REGENERATION_PASS: all 2432 bytes identical', flush=True); c.status()
        elif a.action == 'hold':
            job = c.generate('ACVP-1-1')
            c.download(job['handle'], 11, 1632, limit=16)
            c.save_handle(a.state, job['handle']); c.status()
            # status consumed two IDs; save the final sequence too.
            c.save_handle(a.state, job['handle'])
            print('NAMED EXPORT ACTIVE: 16/1632; ready for USB-only interruption', flush=True)
        elif a.action == 'recover':
            c.transaction(encode(6, c.request_id + 1, old['token'], 11, 1632, 16,
                                 struct.pack('>I', old['handle'])), expected_status=3)
            c.call(5, 11, 1632, 0, struct.pack('>I', old['handle']), expected_status=6)
            c.log({'event': 'STALE_EXPORT_REJECTED', 'old_session_rejected': True,
                   'old_handle_in_new_session_rejected': True})
            print('STALE_EXPORT_REJECTED: old session and old handle under new session', flush=True)
            fixture_case(c, 'ACVP-1-1', fixtures, 'fixture-after-reconnect'); c.status()
        elif a.action == 'canary':
            c.seed_assembly(canary_inputs()); c.call(7)
            cleared = c.job_status()
            if cleared['handle'] or cleared['job'] or cleared['seed_bytes_retained']:
                raise ValueError('canary console state not cleared')
            result = scan_canary(c.output)
            (c.output / 'canary-scan.json').write_text(json.dumps(result, indent=2) + '\n')
            print(json.dumps(result), flush=True); c.status()
        elif a.action == 'fresh':
            began = time.monotonic(); c.seed_assembly(fresh_inputs())
            handle = struct.unpack('>I', c.call(13)['payload'])[0]
            job = c.job_status(long=True)
            if job['job'] != 4 or job['handle'] != handle or job['seed_bytes_retained']:
                raise ValueError('fresh generation incomplete')
            public, public_seconds = c.download(handle, 10, 800)
            c.call(5, 11, 1632, 0, struct.pack('>I', handle), expected_status=9)
            c.call(6, 11, 1632, 0, struct.pack('>I', handle), expected_status=9)
            (c.output / 'fresh-public-ek.bin').write_bytes(public)
            report = dict(event='FRESH_PASS', public_bytes=800, handle=handle, native_keygen_vb=job['native_keygen_vb'],
                          public_transfer_seconds=public_seconds, end_to_end_seconds=time.monotonic() - began,
                          private_begin_denied=True, private_get_denied=True, seed_bytes_retained=job['seed_bytes_retained'],
                          ek_sha256=hashlib.sha256(public).hexdigest())
            c.log(report); print(json.dumps(report), flush=True)
            c.status()  # physical memory while fresh keys are still resident
            c.call(7)  # explicit end of fresh demonstration; clear private state
            cleared = c.job_status()
            if cleared['handle'] or cleared['job'] or cleared['policy']:
                raise ValueError('fresh state not cleared')
            c.log({'event': 'FRESH_STATE_CLEARED', 'handle': 0, 'job': 0, 'policy': 0})
            print('FRESH_STATE_CLEARED', flush=True)
    except Exception as e:
        if a.action in ('fresh', 'canary'):
            try:
                c.hello(vendor_timeout=30); c.call(7)
                c.log({'event': 'ABORT_STATE_CLEARED'})
            except Exception:
                c.log({'event': 'ABORT_CLEANUP_UNCONFIRMED', 'recovery': 'fresh handshake required; no generation retry'})
        print(json.dumps({'result': 'FAIL', 'error': str(e)}), flush=True); return 1
    finally:
        c.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())
