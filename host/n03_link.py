#!/usr/bin/env python3
"""Disposable N3 framed transfers. No deploy/reset commands. Standard library only."""
import argparse
import binascii
import fcntl
import json
import os
from pathlib import Path
import secrets
import struct
import sys
import time
import uuid
from n02_cli import invoke

FRAME = 40
CHUNK = 16
MAX_OBJECT = 1632


def encode(command, request_id, session=0, kind=0, total=0, offset=0, payload=b'',
           status=0, message_type=1, version=1):
    if len(payload) > 16:
        raise ValueError('payload exceeds chunk')
    header = struct.pack('>2sBBBBIIBBHHH', b'\xc3\x5a', version, message_type, command,
                         status, request_id, session, kind, len(payload), total, offset, 0)
    data = header + payload.ljust(16, b'\0')
    return data + struct.pack('>H', binascii.crc_hqx(data, 0xffff))


def decode(data):
    if len(data) != FRAME or data[:2] != b'\xc3\x5a':
        raise ValueError('frame length/magic')
    if binascii.crc_hqx(data[:38], 0xffff) != int.from_bytes(data[38:], 'big'):
        raise ValueError('CRC mismatch')
    fields = struct.unpack('>2sBBBBIIBBHHH', data[:22])
    _, version, typ, cmd, status, req, session, kind, length, total, offset, reserved = fields
    if length > 16 or reserved or any(data[22 + length:38]):
        raise ValueError('invalid length/reserved/padding')
    return dict(version=version, type=typ, command=cmd, status=status, id=req,
                session=session, kind=kind, total=total, offset=offset, payload=data[22:22 + length])


class Decoder:
    """Incremental host decoder: <=40 buffered, finite search and 2s deadline."""
    def __init__(self):
        self.buffer = bytearray()
        self.started = None
        self.discarded = 0

    def feed(self, data, now):
        if self.started is not None and now - self.started >= 2:
            self.buffer.clear(); self.started = None; self.discarded = 0
        frames = []
        for byte in data:
            if not self.buffer:
                self.started = now
            self.buffer.append(byte)
            while len(self.buffer) >= 2 and self.buffer[:2] != b'\xc3\x5a':
                del self.buffer[0]; self.discarded += 1
            if self.discarded >= 4096:
                self.buffer.clear(); self.discarded = 0; self.started = None
            if len(self.buffer) == FRAME:
                try:
                    frame = decode(bytes(self.buffer))
                except ValueError:
                    del self.buffer[0]; self.discarded += 1
                else:
                    frames.append(frame); self.buffer.clear(); self.started = None; self.discarded = 0
        return frames


def pattern(kind, length):
    if kind == 1:
        return bytes(length)
    if kind == 2:
        return (bytes(range(256)) * ((length + 255) // 256))[:length]
    if kind == 3:
        return b'\xa5' * length
    if kind == 4:
        return bytes((73 * i + 19 * (i // 256) + 41) % 256 for i in range(length))
    raise ValueError('object kind')


def compare(actual, expected):
    for i, (a, b) in enumerate(zip(actual, expected)):
        if a != b:
            raise ValueError(f'first differing offset {i}: got {a:02x}, expected {b:02x}')
    if len(actual) != len(expected):
        raise ValueError(f'first differing offset {min(len(actual), len(expected))}: length {len(actual)} != {len(expected)}')


class Client:
    def __init__(self, vendor, port, output, build):
        self.vendor = Path(vendor).resolve(); self.port = str(port)
        self.output = Path(output).resolve(); self.output.mkdir(parents=True, exist_ok=True)
        self.build = build; self.token = 0; self.request_id = 0; self.chunk = 16
        self.last_request = None; self.timings = []
        self.lock = (Path('/tmp') / f'cryptogenesis-n02-{os.getuid()}.lock').open('a')
        fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)  # shared with N2 owner

    def close(self):
        self.lock.close()

    def log(self, row):
        with (self.output / 'transcript.jsonl').open('a') as f:
            f.write(json.dumps(row) + '\n')

    def transaction(self, wire, expected_status=0, prefix=None, pause=0, send_only=False, lead=b'', only_bytes=0, vendor_timeout=8):
        if vendor_timeout not in (8, 30):
            raise ValueError('supported vendor deadlines are 8 or 30 seconds')
        directory = self.output / ('attempt-' + uuid.uuid4().hex)
        directory.mkdir(); (directory / 'request.bin').write_bytes(wire)
        report = {'directory': str(directory), 'request_hex': wire.hex(), 'pid': os.getpid(), 'port': self.port}
        began = time.monotonic()
        try:
            if not os.path.exists(self.port) or not os.access(self.port, os.R_OK | os.W_OK):
                raise PermissionError('device unavailable/inaccessible')
            base = [sys.executable, str(self.vendor / 'edlink.py'), '.link', '--port', self.port]
            data = lead + wire
            if only_bytes:
                data = data[:only_bytes]; send_only = True
            if prefix:
                part = directory / 'prefix.bin'; part.write_bytes(wire[:prefix])
                invoke(base + ['fifowr', '--file', str(part)], directory, 'prefix', 10)
                time.sleep(pause); data = wire[prefix:]
            tx = directory / 'tx.bin'; tx.write_bytes(data)
            if send_only:
                invoke(base + ['fifowr', '--file', str(tx)], directory, 'tx-only', 10)
                report['result'] = 'SENT_WITHOUT_READ'; return None
            response = directory / 'response.bin'
            assert not response.exists()
            invoke(base + ['fifowr', '--file', str(tx), 'usbrd', '--len', '40', '--tout', str(vendor_timeout * 1000),
                           '--file', str(response)], directory, 'transaction', 12 if vendor_timeout == 8 else 35)
            raw = response.read_bytes(); report['response_hex'] = raw.hex()
            reply = decode(raw); request = decode(wire)
            if reply['version'] != 1 or reply['type'] != 2:
                raise ValueError('unsupported reply version/type')
            if reply['id'] != request['id'] or reply['command'] != request['command']:
                raise ValueError('wrong reply ID/command')
            if reply['status'] != expected_status:
                raise ValueError(f'status {reply["status"]}, expected {expected_status}; offset {reply["offset"]}')
            if expected_status == 0:
                expected_token = int.from_bytes(request['payload'][:4], 'big') if request['command'] == 1 else request['session']
                if reply['session'] != expected_token:
                    raise ValueError('stale reply session')
                if any(reply[k] != request[k] for k in ('kind', 'total', 'offset')):
                    raise ValueError('wrong reply object binding')
            report['reply'] = {k: (v.hex() if isinstance(v, bytes) else v) for k, v in reply.items()}
            report['result'] = 'PASS'; return reply
        except Exception as e:
            report['result'] = 'FAIL'; report['error'] = str(e); raise
        finally:
            report['seconds'] = time.monotonic() - began
            self.timings.append(report['seconds'])
            (directory / 'result.json').write_text(json.dumps(report, indent=2) + '\n')
            self.log(report)

    def call(self, command, kind=0, total=0, offset=0, payload=b'', expected_status=0, **kwargs):
        self.request_id += 1
        wire = encode(command, self.request_id, self.token, kind, total, offset, payload)
        self.last_request = wire
        return self.transaction(wire, expected_status, **kwargs)

    def hello(self, offer=16):
        fresh = secrets.randbits(32) or 1
        while fresh == self.token:
            fresh = secrets.randbits(32) or 1
        wire = encode(1, 1, payload=struct.pack('>IB', fresh, offer))
        reply = self.transaction(wire)
        self.chunk, mask, maximum = struct.unpack('>BHH', reply['payload'])
        if self.chunk != min(offer, 16) or mask != 0x3fe or maximum != 1632:
            raise ValueError('capabilities mismatch')
        self.token = fresh; self.request_id = 1; self.last_request = wire
        build = self.call(8, kind=2)['payload'].decode('ascii')
        if build != self.build:
            raise ValueError(f'wrong build {build}')
        return reply

    def status(self):
        a = self.call(8)['payload']; b = self.call(8, kind=1)['payload']
        completed, uptime, errors, rejects = struct.unpack('>IIII', a)
        free, stack, active, ready, chunk, used, total, cursor, pads = struct.unpack('>HHBBBBHHI', b)
        result = dict(completed=completed, uptime_vb=uptime, errors=errors, tx_rejects=rejects,
                      free_heap=free, stack=stack, active=active, ready=ready, chunk=chunk,
                      parser_used=used, total=total, cursor=cursor, pad_edges=pads)
        self.log({'event': 'STATUS', **result}); print(json.dumps(result), flush=True); return result

    def transfer(self, direction, kind, length):
        expected = pattern(kind, length); began = time.monotonic(); start_sample = len(self.timings)
        self.call(2 if direction == 'upload' else 5, kind, length)
        received = bytearray()
        for offset in range(0, length, self.chunk):
            payload = expected[offset:offset + self.chunk] if direction == 'upload' else b''
            r = self.call(3 if direction == 'upload' else 6, kind, length, offset, payload)
            if direction == 'download':
                received.extend(r['payload'])
        if direction == 'upload':
            self.call(4, kind, length, length)  # ROM verifies all bytes before publication
        else:
            compare(bytes(received), expected)
        seconds = time.monotonic() - began
        result = dict(event='TRANSFER_PASS', direction=direction, kind=kind, bytes=length,
                      seconds=seconds, payload_bytes_per_second=length / seconds,
                      roundtrips=len(self.timings) - start_sample, includes='Mono/edlink startup, frame transport and Python orchestration')
        self.log(result); print(json.dumps(result), flush=True)
        return result

    def save(self, path):
        Path(path).write_text(json.dumps({'token': self.token, 'request_id': self.request_id, 'chunk': self.chunk,
                                        'last_request': self.last_request.hex() if self.last_request else None}) + '\n')

    def load(self, path):
        data = json.loads(Path(path).read_text()); self.token = data['token']
        self.request_id = data['request_id']; self.chunk = data['chunk']
        self.last_request = bytes.fromhex(data['last_request']) if data['last_request'] else None


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--vendor', required=True); p.add_argument('--port', required=True)
    p.add_argument('--output', required=True); p.add_argument('--build', required=True)
    p.add_argument('--state', required=True)
    p.add_argument('action', choices=['smoke', 'faults', 'matrix', 'hold', 'recover', 'reset-recover', 'resume', 'status'])
    a = p.parse_args(); c = Client(a.vendor, a.port, a.output, a.build)
    try:
        if a.action in ('resume', 'status'):
            c.load(a.state)
        elif a.action in ('recover', 'reset-recover'):
            old = json.loads(Path(a.state).read_text())
            if a.action == 'reset-recover':
                stale = c.transaction(encode(3, old['request_id'] + 1, old['token'], 2, 1632, 16, pattern(2, 32)[16:]), expected_status=3)
                if stale['session'] != 0:
                    raise ValueError('reset did not clear the session before handshake')
            c.token = old['token']
            c.hello()
            c.transaction(encode(3, c.request_id + 1, old['token'], 2, 1632, 16, pattern(2, 32)[16:]), expected_status=3)
        else:
            c.hello()
        if a.action == 'smoke':
            payload = bytes.fromhex('0080ff') + bytes(range(13))
            compare(c.call(9, payload=payload)['payload'], payload)
            c.status()
        elif a.action == 'faults':
            # Wrong ID/version must not advance sequence; exact binary control check.
            c.transaction(encode(9, c.request_id + 11, c.token), expected_status=4)
            c.transaction(encode(9, c.request_id + 1, c.token, version=2), expected_status=2)
            bad = bytearray(encode(9, c.request_id + 1, c.token)); bad[30] ^= 0x80
            compare(c.call(9, payload=b'after-corrupt', lead=bytes(bad))['payload'], b'after-corrupt')
            partial = encode(9, c.request_id + 1, c.token)
            c.transaction(partial, only_bytes=17); time.sleep(2.2)
            compare(c.call(9, payload=b'after-expiry')['payload'], b'after-expiry')
            compare(c.call(9, payload=b'fragmented', prefix=17, pause=.2)['payload'], b'fragmented')
            c.call(2, 2, 32)
            c.call(3, 2, 32, 1, bytes(range(16)), expected_status=6)
            c.call(3, 2, 32, 0, b'wrong', expected_status=7)
            before = struct.unpack('>IIII', c.call(8)['payload'])[0]
            c.call(3, 2, 32, 0, bytes(range(16)), send_only=True)
            # Deliberately lose accepted-chunk reply; exact retry, no double copy.
            c.transaction(c.last_request)
            after = struct.unpack('>IIII', c.call(8)['payload'])[0]
            if after != before + 2:
                raise ValueError('retry counted twice')
            c.call(3, 2, 32, 16, bytes(range(16, 32))); c.call(4, 2, 32, 32)
            c.hello(offer=8); c.transfer('upload', 2, 17); c.transfer('download', 2, 17)
            c.status()
        elif a.action == 'matrix':
            for length, kind in [(15, 2), (16, 2), (17, 2), (32, 1), (768, 2), (800, 3), (1632, 4)]:
                for direction in ('upload', 'download'):
                    c.transfer(direction, kind, length)
            c.status()
        elif a.action == 'hold':
            c.call(2, 2, 1632); c.call(3, 2, 1632, 0, pattern(2, 16)); c.status()
            print('ACTIVE UPLOAD: 16/1632 bytes accepted; waiting for manual interruption', flush=True)
        elif a.action in ('recover', 'reset-recover', 'resume'):
            c.transfer('upload', 2, 32); c.transfer('download', 2, 32); c.status()
        elif a.action == 'status':
            c.status()
        c.save(a.state)
    except Exception as e:
        print(json.dumps({'result': 'FAIL', 'error': str(e)}), flush=True); return 1
    finally:
        c.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())
