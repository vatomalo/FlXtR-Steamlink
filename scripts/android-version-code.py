#!/usr/bin/env python3
"""The next Android version code: above the published channel and above --floor.

GitHub Actions (2000 + run number) and SkyLoft (channel + 1) both publish to one
channel. Counting apart, they gave 2510 to two different commits on 2026-12-24,
and phones never got the newer one. Actions asks here now; SkyLoft's script
(build-skyloft-android.sh) follows the same rule and also counts its local APK.
"""
import argparse,json,time,urllib.request
CHANNEL='https://github.com/vatomalo/FlXtR-Steamlink/releases/download/android-latest/android.json'
def next_code(channel,floor):return max(int(channel)+1,int(floor))
def published(url=CHANNEL,tries=3):
    for attempt in range(tries):
        try:
            request=urllib.request.Request(url+'?check='+str(time.time_ns()),headers={'Cache-Control':'no-cache'})
            return int(json.load(urllib.request.urlopen(request,timeout=15))['versionCode'])
        except Exception:
            if attempt+1==tries:raise
            time.sleep(2**attempt)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--floor',type=int,default=1)
    print(next_code(published(),parser.parse_args().floor))
