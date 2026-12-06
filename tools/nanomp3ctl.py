#!/usr/bin/env python3
"""NanoMP3 command-line controller over the Tang Nano 20K's USB serial port (BL616 bridge).

Every command answers zero or more data lines and then exactly one final line, OK or
ERR <code> <text>; asynchronous events start with '!'. This tool sends a command, collects the
answer up to the final line, and hands events to a callback.

  nanomp3ctl.py -p /dev/ttyUSB1                 interactive prompt (events are printed as they come)
  nanomp3ctl.py -p /dev/ttyUSB1 --run test.txt  run a script: one command per line, stop at the first ERR
  nanomp3ctl.py -p /dev/ttyUSB1 --watch         print 'stat' once per second
  nanomp3ctl.py -p /dev/ttyUSB1 play 3          run one command and exit

Requires pyserial (pip install pyserial).
"""
import argparse
import sys
import time

try:
    import serial
except ImportError:
    sys.exit('pyserial is required: pip install pyserial')


class NanoMP3:
    def __init__(self, port, baud=115200, on_event=None, timeout=10.0):
        self.s = serial.Serial(port, baud, timeout=0.1)
        self.on_event = on_event or (lambda line: print(line))
        self.timeout = timeout
        self.buf = b''

    def _lines(self):
        data = self.s.read(4096)
        self.buf += data
        while b'\n' in self.buf:
            line, self.buf = self.buf.split(b'\n', 1)
            yield line.decode('utf-8', 'replace').rstrip('\r')

    def poll_events(self):
        for line in self._lines():
            if line.startswith('!'):
                self.on_event(line)

    def cmd(self, text, timeout=None):
        """Sends one command; returns (ok, data_lines, final_line)."""
        self.poll_events()
        self.s.write((text + '\r').encode())
        data, t0 = [], time.time()
        echo_seen = False
        while time.time() - t0 < (timeout or self.timeout):
            for line in self._lines():
                if line.startswith('!'):
                    self.on_event(line)
                elif not echo_seen and line.strip() == text.strip():
                    echo_seen = True                  # the line editor echoes the command
                elif line == 'OK' or line.startswith('ERR '):
                    return line == 'OK', data, line
                else:
                    data.append(line)
        raise TimeoutError(f'no answer to {text!r}')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('-p', '--port', required=True)
    ap.add_argument('-b', '--baud', type=int, default=115200)
    ap.add_argument('--run', help='script file, one command per line')
    ap.add_argument('--watch', action='store_true', help="print 'stat' once per second")
    ap.add_argument('command', nargs='*')
    a = ap.parse_args()
    dev = NanoMP3(a.port, a.baud)
    if a.command:
        ok, data, final = dev.cmd(' '.join(a.command), timeout=120)
        print('\n'.join(data + [final]))
        sys.exit(0 if ok else 1)
    if a.run:
        for line in open(a.run):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            if line.startswith('sleep '):
                time.sleep(float(line.split()[1]))
                continue
            ok, data, final = dev.cmd(line, timeout=120)
            print(f'> {line}')
            print('\n'.join(data + [final]))
            if not ok:
                sys.exit(1)
        return
    if a.watch:
        while True:
            ok, data, final = dev.cmd('stat')
            print(time.strftime('%H:%M:%S'), ' | '.join(data))
            time.sleep(1)
    dev.cmd('events on')
    while True:
        try:
            line = input('> ')
        except EOFError:
            break
        if not line.strip():
            dev.poll_events()
            continue
        try:
            ok, data, final = dev.cmd(line, timeout=120)
            print('\n'.join(data + [final]))
        except TimeoutError as e:
            print(e)


if __name__ == '__main__':
    main()
