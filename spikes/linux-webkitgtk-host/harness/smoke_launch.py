"""Developer check: launch the spike once, print state and contexts, take a screenshot."""
import json
import sys
import time

import spikelib as S

with S.Session('smoke') as s:
    app = s.launch(start_url=s.origin_a + '/probes/basic.html')
    app.wait_load(timeout=20, since=0)
    time.sleep(1.0)
    st = app.state()
    print(json.dumps(st, indent=1)[:4000])
    print(json.dumps(app.call('contexts'), indent=1))
    shot = s.screenshot(s.dir + '/smoke.png', crop=(0, 0, 1280, 800))
    print('screenshot', shot)
    for e in app.all_events():
        if e['ev'] in ('chrome.report', 'security', 'layout.insets', 'content.load', 'host.installed'):
            print(json.dumps(e, ensure_ascii=False)[:600])
    print('procs', [(p['pid'], p['comm']) for p in S.tree(app.pid)])
    app.quit()
    sys.stdout.flush()
