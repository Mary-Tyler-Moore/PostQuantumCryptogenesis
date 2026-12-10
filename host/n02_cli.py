#!/usr/bin/env python3
"""N2 bench client. Uses vendor fifowr/usbrd, never deploys or resets.

One invocation is one request. Keep final write/read in one vendor connection.
Separate write/read connections lost the reply on the N2 physical bench.
Wire details are in src/portable/n02_probe.h. Not the future N3 protocol.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import secrets
import signal
import struct
import subprocess
import sys
import time
import uuid

COMMANDS = {'ping': 1, 'echo': 2, 'version': 3, 'counter': 4, 'uptime': 5, 'multiply': 6}


def request(command, payload):
    if len(payload) > 24:
        raise ValueError('payload exceeds 24 bytes')
    return b'N2' + bytes([command, len(payload)]) + payload


def verify(data, command, expected):
    if len(data) < 13 or data[:4] != b'N2' + bytes([command, 0]):
        raise ValueError('missing/malformed response or nonzero status')
    if len(data) != 13 + data[4]:
        raise ValueError('response length mismatch (including trailing bytes)')
    counter, uptime = struct.unpack('>II', data[5:13])
    payload = data[13:]
    if expected is not None and payload != expected:
        raise ValueError('full payload mismatch')
    if command == 4 and payload != struct.pack('>I', counter):
        raise ValueError('counter payload mismatch')
    if command == 5 and payload != struct.pack('>I', uptime):
        raise ValueError('uptime payload mismatch')
    return {'counter': counter, 'uptime_vb': uptime, 'payload_hex': payload.hex()}


def invoke(argv, directory, name, timeout):
    began = time.monotonic()
    with subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          start_new_session=True) as child:
        try:
            stdout, stderr = child.communicate(timeout=timeout)
            result = {'argv': argv, 'returncode': child.returncode,
                      'stdout': stdout.decode(errors='replace'), 'stderr': stderr.decode(errors='replace')}
        except subprocess.TimeoutExpired:
            # edlink.py launches Mono: kill the entire group, not only its wrapper.
            os.killpg(child.pid, signal.SIGKILL)
            stdout, stderr = child.communicate()
            result = {'argv': argv, 'timeout': timeout,
                      'stdout': stdout.decode(errors='replace'), 'stderr': stderr.decode(errors='replace')}
    result['seconds'] = time.monotonic() - began
    (directory / (name + '.json')).write_text(json.dumps(result, indent=2) + '\n')
    if result.get('returncode') != 0 or 'ERROR:' in result.get('stderr', ''):
        raise RuntimeError(name + ' failed; inspect saved subprocess output: ' + result.get('stderr', '').strip())


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--vendor', type=Path, required=True)
    p.add_argument('--port', required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--build', required=True, help='expected 12-character probe ID')
    p.add_argument('--timeout', type=float, default=8)
    p.add_argument('--single-session', action='store_true', default=True, help='chain final fifowr and usbrd (default)')
    p.add_argument('--separate-sessions', action='store_false', dest='single_session',
                   help='diagnostic only: separate write/read; lost replies on the N2 bench')
    p.add_argument('--split-at', type=int, default=0)
    p.add_argument('--pause', type=float, default=10)
    p.add_argument('--only-prefix', type=int, default=0, help='send incomplete input, no response read')
    p.add_argument('command', choices=COMMANDS)
    p.add_argument('operands', nargs='*', type=int)
    p.add_argument('--hex', default='0080ff4e32')
    a = p.parse_args()
    if not 1 <= a.timeout <= 20 or not 0 <= a.pause <= 20:
        p.error('timeout must be 1..20 seconds, pause 0..20')
    if len(a.build) != 12:
        p.error('build must be 12 characters')
    cmd = COMMANDS[a.command]
    expected = None
    payload = b''
    if cmd == 1:
        payload = secrets.token_bytes(12); expected = b'PONG' + payload
    elif cmd == 2:
        payload = bytes.fromhex(a.hex); expected = payload
    elif cmd == 3:
        expected = a.build.encode('ascii')
    elif cmd == 6:
        if len(a.operands) != 2 or any(n < -32768 or n > 32767 for n in a.operands):
            p.error('multiply requires two signed 16-bit operands')
        payload = struct.pack('>hh', *a.operands)
        expected = struct.pack('>i', a.operands[0] * a.operands[1])
    elif a.operands:
        p.error('unexpected operands')
    wire = request(cmd, payload)
    a.output.mkdir(parents=True, exist_ok=True)
    directory = a.output / (time.strftime('%Y%m%d-%H%M%S') + '-' + uuid.uuid4().hex[:12])
    directory.mkdir()  # new response path on every attempt, including failed attempts
    (directory / 'request.bin').write_bytes(wire)
    report = {'command': a.command, 'request_hex': wire.hex(), 'expected_hex': None if expected is None else expected.hex(),
              'port': a.port, 'build': a.build, 'groups': os.getgroups(), 'pid': os.getpid(),
              'directory': str(directory), 'split_at': a.split_at, 'pause': a.pause, 'only_prefix': a.only_prefix, 'single_session': a.single_session}
    print(json.dumps({'START': report}), flush=True)
    try:
        lock = Path('/tmp') / ('cryptogenesis-n02-' + str(os.getuid()) + '.lock')
        with lock.open('a') as handle:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            if not os.path.exists(a.port) or not os.access(a.port, os.R_OK | os.W_OK):
                raise PermissionError('device unavailable or inaccessible in this execution context')
            vendor = a.vendor.resolve() / 'edlink.py'
            base = [sys.executable, str(vendor), '.link', '--port', a.port]
            def tx(data, name):
                path = directory / (name + '.bin'); path.write_bytes(data)
                invoke(base + ['fifowr', '--file', str(path.resolve())], directory, name, a.timeout)
            if a.only_prefix:
                if not 0 < a.only_prefix < len(wire):
                    raise ValueError('prefix must be shorter than the whole request')
                tx(wire[:a.only_prefix], 'prefix')
                report['result'] = 'INCOMPLETE_INPUT_SENT'
            else:
                if a.split_at:
                    if not 0 < a.split_at < len(wire):
                        raise ValueError('split must be inside request')
                    tx(wire[:a.split_at], 'part1')
                    progress = json.dumps({'event': 'PARTIAL_SENT', 'pause_seconds': a.pause,
                                           'action': 'press/release A; observe heartbeat', 'directory': str(directory)})
                    with (a.output / 'transcript.jsonl').open('a') as log:
                        log.write(progress + '\n')
                    print(progress, flush=True)
                    time.sleep(a.pause)
                    final_bytes = wire[a.split_at:]
                else:
                    final_bytes = wire
                if not a.single_session:
                    tx(final_bytes, 'tx')
                # All commands have a known full response size.
                size = 13 + (len(expected) if expected is not None else 4)
                response = directory / 'response.bin'
                if response.exists():
                    raise FileExistsError('response file already exists')
                receive = ['usbrd', '--len', str(size), '--tout', str(int(a.timeout * 1000)),
                           '--file', str(response.resolve())]
                if a.single_session:
                    final_path = directory / 'final-tx.bin'; final_path.write_bytes(final_bytes)
                    invoke(base + ['fifowr', '--file', str(final_path.resolve())] + receive,
                           directory, 'tx-rx-session', a.timeout + 2)
                else:
                    invoke(base + receive, directory, 'rx', a.timeout + 2)
                data = response.read_bytes()
                report['response_hex'] = data.hex()
                report.update(verify(data, cmd, expected))
                if cmd == 6:
                    report['product'] = struct.unpack('>i', data[13:])[0]
                report['result'] = 'PASS'
    except Exception as e:
        report['result'] = 'FAIL'; report['error'] = str(e)
    (directory / 'result.json').write_text(json.dumps(report, indent=2) + '\n')
    line = json.dumps(report)
    with (a.output / 'transcript.jsonl').open('a') as log:
        log.write(line + '\n')
    print(line, flush=True)
    return 0 if report['result'] != 'FAIL' else 1


if __name__ == '__main__':
    sys.exit(main())
