#!/usr/bin/env python3
"""Run the packaged relay and a peer test on an ephemeral loopback-only port."""
import argparse
from pathlib import Path
import queue
import subprocess
import threading

def check(relay, peer, args, limit):
    proc=subprocess.Popen([relay, "--bind", "127.0.0.1", "--port", "0"],
                          stdout=subprocess.PIPE, text=True)
    try:
        line=queue.Queue()
        threading.Thread(target=lambda: line.put(proc.stdout.readline()),daemon=True).start()
        address=line.get(timeout=12).strip().split()[-1].split(":")
        if len(address)!=2 or address[0]!="127.0.0.1" or not 0<int(address[1])<=65535:
            raise ValueError("Missing loopback port")
        subprocess.run([peer,*args,address[1]],check=True,timeout=limit)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)
        proc.stdout.close()

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("relay",type=Path)
    parser.add_argument("test",type=Path)
    parser.add_argument("args",nargs="*")
    parser.add_argument("--timeout",type=int,default=45)
    options=parser.parse_args()
    check(options.relay.resolve(),options.test.resolve(),options.args,options.timeout)
