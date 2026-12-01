#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run controlled failures in one long-lived native fixture and report recovery/RSS."""
import argparse
import csv
import json
from pathlib import Path
import subprocess
import sys
import time

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--engine',type=Path,required=True,help='test_recovery_endurance executable')
    p.add_argument('--cycles',type=int,default=256)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--growth-mib',type=float,default=16,help='Maximum RSS growth after 8 warm-up cycles')
    a=p.parse_args()
    if not 16<=a.cycles<=10000000 or a.growth_mib<0:p.error('Use at least 16 cycles and a nonnegative growth budget')
    a.output.mkdir(parents=True,exist_ok=False)
    samples=a.output/'memory.csv';start=time.monotonic()
    with (a.output/'run.log').open('w') as log:
        result=subprocess.run([str(a.engine.resolve()),'--cycles',str(a.cycles),'--csv',str(samples)],stdout=log,stderr=subprocess.STDOUT)
    count=0;recovered=True;low=high=None
    if samples.exists():
        with samples.open() as stream:
            for row in csv.DictReader(stream):
                count+=1;recovered=recovered and row['recovered']=='1'
                rss=int(row['rss_bytes'])
                if count>8 and rss>0:
                    low=rss if low is None else min(low,rss)
                    high=rss if high is None else max(high,rss)
    growth=high-low if high is not None else None
    recovered=recovered and count==a.cycles
    memory=growth is not None and growth<=a.growth_mib*1024*1024
    report={'format':1,'cycles_requested':a.cycles,'cycles_completed':count,'duration_seconds':round(time.monotonic()-start,2),'process_exit':result.returncode,'recovery_passed':recovered,'rss_growth_bytes':growth,'rss_budget_bytes':int(a.growth_mib*1024*1024),'memory_budget_passed':memory,'passed':result.returncode==0 and recovered and memory,'faults':['service outage','private restore cancellation','account replacement during backup','atomic save failure','publication interruption','gamepad disconnect and reconnect'],'limits':'Synthetic transport and virtual controllers; RSS after warm-up is a budget check, not proof of absence of leaks. Physical device checks remain pending.'}
    (a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return 0 if report['passed'] else 1
if __name__=='__main__':sys.exit(main())
