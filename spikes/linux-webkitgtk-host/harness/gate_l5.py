"""L5: engine hardening (design D15, security-critical).

Pass criterion: sandbox active for content web processes (process namespaces checked); inspector
variables scrubbed and no inspector listening; forbidden settings off; TLS errors enforced;
renderer-isolation behavior recorded.
"""
import re
import socket
import time

import spikelib as S

g = S.Gate('L5')
MUST_BE_FALSE = ['enable-developer-extras', 'enable-write-console-messages-to-stdout',
                 'allow-file-access-from-file-urls', 'allow-universal-access-from-file-urls']
NS = ('user', 'pid', 'net', 'mnt', 'ipc', 'uts', 'cgroup')


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


def kind_of(p):
    c = p['comm']
    for k in ('WebKitWebProces', 'WebKitNetworkPr', 'WebKitGPUProces', 'bwrap', 'xdg-dbus-proxy'):
        if c.startswith(k):
            return {'WebKitWebProces': 'web', 'WebKitNetworkPr': 'network', 'WebKitGPUProces': 'gpu'}.get(k, k)
    return c


def describe(ui, p):
    same = {n: p['ns'].get(n) == ui['ns'].get(n) for n in NS}
    return {'pid': p['pid'], 'ppid': p['ppid'], 'kind': kind_of(p), 'comm': p['comm'],
            'ns_shared_with_ui': same, 'seccomp': p['seccomp'], 'no_new_privs': p['no_new_privs'],
            'nspid': p['nspid'], 'uid': p['uid'], 'cap_eff': p['cap_eff']}


def snapshot(app):
    ui = S.proc_info(app.proc.pid)
    procs = S.tree(app.proc.pid)
    return ui, [describe(ui, p) for p in procs]


def web_set(snap):
    return {p['pid']: p for p in snap[1] if p['kind'] == 'web'}


def sandboxed(d):
    return not d['ns_shared_with_ui']['pid'] and not d['ns_shared_with_ui']['user'] and d['seccomp'] == '2'


def listeners_for(pids, ports):
    out = []
    for line in S.listening_tcp().splitlines():
        m = re.search(r'pid=(\d+)', line)
        port = line.split()[3].rsplit(':', 1)[-1] if len(line.split()) > 3 else ''
        if (m and int(m.group(1)) in pids) or port in {str(p) for p in ports}:
            out.append(line.strip())
    return out


def mounts_of(pid):
    """(mount point, 'ro'/'rw') for each mount in the process's mount namespace."""
    try:
        with open(f'/proc/{pid}/mountinfo') as f:
            out = []
            for line in f:
                parts = line.split()
                fstype = parts[parts.index('-') + 1]
                root = parts[3]
                if root.startswith('/home/'):
                    root = '<host path of the same directory>'  # keep host paths out of the evidence
                elif root.startswith('/var/lib/docker/'):
                    root = '<docker-managed file>'
                # mount point, ro/rw, filesystem type, root of the mount within its filesystem
                out.append((parts[4], 'ro' if 'ro' in parts[5].split(',') else 'rw', fstype, root))
            return out
    except OSError as e:
        return f'unreadable: {e.strerror}'


with S.Session('l5') as s:
    p_ins, p_http = free_port(), free_port()
    hostile = {
        'WEBKIT_INSPECTOR_SERVER': f'127.0.0.1:{p_ins}',
        'WEBKIT_INSPECTOR_HTTP_SERVER': f'127.0.0.1:{p_http}',
        'WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS': '1',
        'WEBKIT_INJECTED_BUNDLE_PATH': '/nonexistent/vb-spike-bundle',
        'JSC_useJIT': 'false',
        'WEBKIT_INSPECTOR_EXTRA_FUTURE_VAR': '1',
    }
    g.data['hostile_env_at_launch'] = sorted(hostile)
    app = s.launch(start_url=s.origin_a + '/probes/basic.html', env=hostile)
    app.wait_load(since=0, uri_part='basic.html')
    time.sleep(2.0)

    # 1. Environment scrub.
    ignored = sorted(e['var'] for e in app.all_events() if e['ev'] == 'security' and e.get('kind') == 'engine-env-var-ignored')
    g.check('startup scrub removed every hostile engine variable (security events logged, names only)',
            ignored == sorted(hostile), ignored=ignored)
    snap = snapshot(app)
    ui = snap[0]
    kids_env = {}
    for d in snap[1]:
        env = S.environ_of(d['pid'])
        kids_env[f"{d['kind']}:{d['pid']}"] = (sorted(k.split('=', 1)[0] for k in env if k.startswith(('WEBKIT_', 'JSC_')))
                                               if isinstance(env, list) else env)
    g.data['engine_vars_in_child_environ'] = kids_env
    g.check('no WebKit/JSC variable reaches any child process (web, network, GPU, bwrap, dbus-proxy)',
            all(v == [] for v in kids_env.values() if isinstance(v, list)) and any(isinstance(v, list) for v in kids_env.values()),
            child_env=kids_env)
    ui_env = S.environ_of(app.proc.pid)
    ui_env_names = sorted(k.split('=', 1)[0] for k in ui_env if k.startswith(('WEBKIT_', 'JSC_'))) if isinstance(ui_env, list) else ui_env
    g.data['ui_proc_environ_engine_vars'] = ui_env_names
    g.note('/proc/<ui>/environ shows the exec-time environment block, which unsetenv() does not rewrite; it lists: '
           f'{ui_env_names}. The effective environment (what WebKit reads and children inherit) is checked through the children above.')
    tree_pids = {app.proc.pid} | {d['pid'] for d in snap[1]}
    lst = listeners_for(tree_pids, [p_ins, p_http])
    g.data['ss_ltnp_all'] = S.listening_tcp().splitlines()
    g.check('no inspector listening: no TCP listener owned by the app process tree, none on the requested inspector ports',
            not lst, listeners=lst, requested_ports=[p_ins, p_http])

    # 2. Sandbox: namespaces, seccomp, no_new_privs.
    g.data['ui_process'] = {'pid': ui['pid'], 'ns': ui['ns'], 'seccomp': ui['seccomp'], 'no_new_privs': ui['no_new_privs']}
    g.data['process_tree_at_start'] = snap[1]
    ctx = app.call('contexts')
    g.data['contexts'] = ctx
    webs = web_set(snap)
    sb = [d for d in webs.values() if sandboxed(d)]
    unsb = [d for d in webs.values() if not sandboxed(d)]
    g.data['web_processes_sandboxed'] = [d['pid'] for d in sb]
    g.data['web_processes_unsandboxed'] = [d['pid'] for d in unsb]
    g.check('content context: sandbox enabled, automation not allowed, TLS errors policy Fail',
            ctx['content']['sandbox_enabled'] and not ctx['content']['automation_allowed'] and ctx['content']['tls_errors_policy'] == 'Fail',
            content={k: ctx['content'][k] for k in ('sandbox_enabled', 'automation_allowed', 'tls_errors_policy', 'process_model')})
    # Which web processes belong to content? Open a second content tab and diff.
    before = set(webs)
    m = app.mark()
    app.call('new_tab', url=s.origin_a + '/probes/basic.html?t=2')
    app.wait_load(since=m, uri_part='t=2')
    time.sleep(1.5)
    snap2 = snapshot(app)
    webs2 = web_set(snap2)
    new_content = [webs2[p] for p in set(webs2) - before]
    g.data['web_processes_added_by_content_tab'] = new_content
    g.check('content web process runs in its own user, pid, net, mnt and uts namespaces with a seccomp filter and NoNewPrivs',
            bool(new_content) and all(sandboxed(d) and not any(d['ns_shared_with_ui'][n] for n in ('user', 'pid', 'net', 'mnt', 'uts'))
                                      and d['no_new_privs'] == '1' for d in new_content),
            new_content=[{k: d[k] for k in ('pid', 'ppid', 'ns_shared_with_ui', 'seccomp', 'no_new_privs', 'nspid')} for d in new_content])
    shared_ipc = [d['pid'] for d in new_content if d['ns_shared_with_ui']['ipc']]
    g.data['content_web_process_shares_ipc_namespace'] = bool(shared_ipc)
    if shared_ipc:
        g.note('FINDING: the sandboxed content web process shares the IPC namespace (System V IPC / shared memory) with the UI process '
               '(X11 session under Xvfb; not tested under Wayland). It also shares the cgroup namespace. Recorded as a Linux sandbox limitation.')
    parents = {d['pid']: next((x['comm'] for x in snap2[1] if x['pid'] == d['ppid']), None) for d in new_content}
    g.data['content_web_process_parents'] = parents
    g.check('content web process is a child of bwrap (bubblewrap), not of the UI process', parents and all(v == 'bwrap' for v in parents.values()), parents=parents)
    mnt = {d['pid']: mounts_of(d['pid']) for d in new_content}
    home = s.env['HOME']
    mnt_summary = {}
    shell_dir = ctx['paths']['chrome_data']
    for pid, mm in mnt.items():
        if isinstance(mm, list):
            under_home = [(x, o) for x, o, _, _ in mm if x == home or x.startswith(home + '/')]
            mnt_summary[pid] = {
                'mount_count': len(mm), 'mounts': mm,
                'home_root_mounted': any(x == home for x, _ in under_home),
                'mounts_under_session_home': under_home,
                'chrome_shell_dir_visible': any(shell_dir == x or shell_dir.startswith(x + '/') for x, _ in under_home),
                'whole_xdg_cache_home_mounted': [o for x, o in under_home if x == s.env['XDG_CACHE_HOME']],
                'tmp_mount': [m for m in mm if m[0] == '/tmp'],
                'rw_mounts': [x for x, o, _, _ in mm if o == 'rw'],
            }
        else:
            mnt_summary[pid] = mm
    g.data['content_web_process_mounts'] = mnt_summary
    ok_m = all(isinstance(v, dict) and not v['home_root_mounted'] and not v['chrome_shell_dir_visible'] for v in mnt_summary.values())
    g.check('content web process mount namespace: session HOME not mounted, chrome Shell/ data dir not visible',
            ok_m and bool(mnt_summary), **{str(p): {k: v[k] for k in ('mount_count', 'mounts_under_session_home', 'tmp_mount')} if isinstance(v, dict) else v
                                          for p, v in mnt_summary.items()})
    if any(isinstance(v, dict) and v['whole_xdg_cache_home_mounted'] for v in mnt_summary.values()):
        g.note('FINDING: WebKit binds the whole $XDG_CACHE_HOME into the content sandbox '
               f"({[v['whole_xdg_cache_home_mounted'] for v in mnt_summary.values() if isinstance(v, dict)]}); on a desktop that exposes "
               'other applications\' caches to a compromised content process. Recorded as a Linux sandbox limitation.')
    net = [d for d in snap2[1] if d['kind'] == 'network']
    gpu = [d for d in snap2[1] if d['kind'] == 'gpu']
    g.data['network_processes'] = net
    g.data['gpu_processes'] = gpu
    g.note(f"network processes: {[(d['pid'], 'sandboxed' if sandboxed(d) else 'NOT sandboxed', {n: d['ns_shared_with_ui'][n] for n in ('user', 'pid', 'net', 'mnt')}) for d in net]}")
    g.note(f"GPU processes: {[(d['pid'], 'sandboxed' if sandboxed(d) else 'NOT sandboxed') for d in gpu]}")
    g.check('chrome context sandbox state recorded (Tauri/wry does not enable the WebKit sandbox for its context)',
            True, chrome_sandbox_enabled=ctx['chrome']['sandbox_enabled'], unsandboxed_web_processes=[d['pid'] for d in unsb])
    if not ctx['chrome']['sandbox_enabled']:
        g.note('FINDING: the chrome (Tauri/wry) WebKitWebContext has sandbox_enabled = false, so the chrome page and the overlay view run in '
               f'unsandboxed web processes ({len(unsb)} at start, sharing the UI process namespaces, no seccomp). Content is unaffected.')

    # 3. Forbidden settings.
    st = app.call('settings', tab=1)
    S.write_evidence('L5', 'settings.json', st)
    bad = {view: {k: st[view].get(k) for k in MUST_BE_FALSE if st[view].get(k) is not False} for view in ('content', 'overlay', 'chrome')}
    g.check('forbidden settings are false on content, overlay and chrome views', not any(bad.values()),
            offending=bad, checked=MUST_BE_FALSE)
    g.data['selected_content_settings'] = {k: st['content'].get(k) for k in (
        'enable-javascript', 'javascript-can-open-windows-automatically', 'javascript-can-access-clipboard', 'enable-media-stream',
        'enable-mock-capture-devices', 'enable-webrtc', 'enable-encrypted-media', 'enable-fullscreen', 'allow-top-navigation-to-data-urls',
        'allow-modal-dialogs', 'enable-back-forward-cache', 'enable-webgl', 'hardware-acceleration-policy', 'user-agent')}
    g.check('no automation session started in the content context', not [e for e in app.all_events() if e.get('kind') == 'content-automation-started'])

    # 4. TLS errors enforced (throwaway CA not trusted by the system).
    m = app.mark()
    app.call('navigate', tab=1, url=s.https_good_origin + '/probes/basic.html?tls=1')
    tls = app.wait_event(lambda e: e['ev'] == 'content.tls-error', since=m, timeout=15)
    time.sleep(1.0)
    evs = app.events(since=m)
    committed = [e for e in evs if e['ev'] == 'content.load' and e.get('event') in ('Committed', 'Finished') and 'tls=1' in (e.get('uri') or '')]
    beacons = [r for r in S.servers.requests() if r.get('server') == 'https-good' and 'basic.html' in r.get('path', '')]
    g.data['tls'] = {'tls_event': tls, 'committed': committed, 'server_saw_page_request': beacons}
    g.check('TLS errors enforced: untrusted certificate fails the load with load-failed-with-tls-errors and nothing commits',
            tls is not None and 'UNKNOWN_CA' in tls['errors'] and not committed, errors=tls and tls['errors'], committed=committed)

    feats = app.call('features')
    S.write_evidence('L5', 'features.json', feats)
    app.quit()

    # 5. Renderer isolation behavior (recorded). Fresh launch so the single content process is known;
    #    a tab's current process is identified by terminating it through the API and seeing which pid exits.
    time.sleep(1.0)
    iso_app = s.launch(start_url=s.origin_a + '/probes/basic.html?iso=1', name='isolation')
    iso_app.wait_load(since=0, uri_part='iso=1')
    time.sleep(1.5)

    def content_pids(a):
        return {p for p, d in web_set(snapshot(a)).items() if sandboxed(d)}

    def current_pid_of_tab(a, tab):
        before = content_pids(a)
        m = a.mark()
        a.call('terminate', tab=tab)
        a.wait_event(lambda e: e['ev'] == 'content.web-process-terminated', since=m, timeout=10)
        time.sleep(1.0)
        gone = sorted(before - content_pids(a))
        m2 = a.mark()
        a.call('reload', tab=tab)
        a.wait_load(tab=tab, since=m2, timeout=15)
        time.sleep(1.0)
        return gone

    iso = {'process_model': ctx['content']['process_model']}
    s0 = content_pids(iso_app)
    iso['content_processes_at_start'] = sorted(s0)
    p1 = sorted(s0)[0] if len(s0) == 1 else None
    iso_app.eval(f"const f = document.createElement('iframe'); f.src = '{s.origin_b}/probes/basic.html?iframe=1'; document.body.appendChild(f); return true", tab=1)
    time.sleep(2.0)
    fr = iso_app.eval("const f = document.querySelector('iframe'); try { return 'readable: ' + f.contentWindow.location.href; } "
                      "catch (e) { return 'cross-origin frame present (' + e.name + ')'; }", tab=1)
    s1 = content_pids(iso_app)
    iso['cross_site_iframe'] = {'frame': fr, 'new_processes': sorted(s1 - s0)}
    # Browser-initiated cross-site navigation (127.0.0.1 -> localhost).
    m = iso_app.mark()
    iso_app.call('navigate', tab=1, url=s.origin_b + '/probes/basic.html?xsite=browser')
    iso_app.wait_load(tab=1, since=m, uri_part='xsite=browser')
    time.sleep(1.5)
    s2 = content_pids(iso_app)
    now = current_pid_of_tab(iso_app, 1)
    iso['browser_initiated_cross_site_navigation'] = {
        'process_before': p1, 'processes_after_nav': sorted(s2), 'tab_process_after_nav': now,
        'swapped': bool(p1 and now and now != [p1]), 'old_process_still_alive_after_nav': bool(p1 and p1 in s2)}
    # Renderer-initiated cross-site navigation (the page sets location). Find the tab's fresh process first.
    p2 = current_pid_of_tab(iso_app, 1)
    m = iso_app.mark()
    iso_app.eval(f"location.href = '{s.origin_a}/probes/basic.html?xsite=renderer'; return true", tab=1)
    iso_app.wait_load(tab=1, since=m, uri_part='xsite=renderer')
    time.sleep(1.5)
    s3 = content_pids(iso_app)
    now2 = current_pid_of_tab(iso_app, 1)
    iso['renderer_initiated_cross_site_navigation'] = {
        'process_before': p2, 'processes_after_nav': sorted(s3), 'tab_process_after_nav': now2,
        'swapped': bool(p2 and now2 and now2 != p2)}
    # Browser-initiated cross-site navigation again, now on a page without a cross-site iframe.
    p3 = now2
    m = iso_app.mark()
    iso_app.call('navigate', tab=1, url=s.origin_b + '/probes/basic.html?xsite=browser-noframe')
    iso_app.wait_load(tab=1, since=m, uri_part='xsite=browser-noframe')
    time.sleep(1.5)
    s4 = content_pids(iso_app)
    now3 = current_pid_of_tab(iso_app, 1)
    iso['browser_initiated_cross_site_navigation_no_iframe'] = {
        'process_before': p3, 'processes_after_nav': sorted(s4), 'tab_process_after_nav': now3,
        'swapped': bool(p3 and now3 and now3 != p3)}
    # Second unrelated tab, same site as the first.
    before = content_pids(iso_app)
    m = iso_app.mark()
    iso_app.call('new_tab', url=s.origin_a + '/probes/basic.html?t=same-site')
    iso_app.wait_load(since=m, uri_part='same-site')
    time.sleep(1.5)
    iso['unrelated_tab_same_site'] = {'new_processes': sorted(content_pids(iso_app) - before)}
    iso_app.quit()
    iso_feats = [f for f in feats if re.search(r'site.?isol|process.?swap|pson|origin.?isol|crossorigin', f['id'] or '', re.I)]
    iso['isolation_related_feature_flags'] = iso_feats
    g.data['renderer_isolation'] = iso
    g.check('renderer-isolation behavior recorded (process model, cross-site iframe, cross-site navigation, unrelated tabs, feature flags)',
            p1 is not None, **{k: v for k, v in iso.items() if k != 'isolation_related_feature_flags'})
    g.note(f"renderer isolation: cross-site iframe in its own process: {bool(iso['cross_site_iframe']['new_processes'])}; "
           f"browser-initiated cross-site navigation swapped process: {iso['browser_initiated_cross_site_navigation']['swapped']}; "
           f"renderer-initiated: {iso['renderer_initiated_cross_site_navigation']['swapped']}; browser-initiated without iframe: "
           f"{iso['browser_initiated_cross_site_navigation_no_iframe']['swapped']}; unrelated same-site tab got a new process: "
           f"{bool(iso['unrelated_tab_same_site']['new_processes'])}; flags: {[(f['id'], f['status'], f['enabled']) for f in iso_feats]}")

    # 5b. TAURI_WEBVIEW_AUTOMATION is read by tauri-runtime-wry (it is how tauri-driver enables WebDriver)
    #     and is not in the engine scrub list. What does it do in a non-e2e build?
    time.sleep(1.0)
    ta = s.launch(start_url=s.origin_a + '/probes/basic.html?tauri-automation=1', env={'TAURI_WEBVIEW_AUTOMATION': 'true'}, name='tauri-automation-env')
    ta.wait_load(since=0, uri_part='tauri-automation')
    time.sleep(1.0)
    tc = ta.call('contexts')
    tsnap = snapshot(ta)
    tl = listeners_for({ta.proc.pid} | {d['pid'] for d in tsnap[1]}, [])
    ta.quit()
    g.data['tauri_webview_automation_env'] = {'chrome_automation_allowed': tc['chrome']['automation_allowed'],
                                              'content_automation_allowed': tc['content']['automation_allowed'], 'listeners': tl}
    g.check('content context stays automation-disabled even with TAURI_WEBVIEW_AUTOMATION=true; no listener opens',
            not tc['content']['automation_allowed'] and not tl, **g.data['tauri_webview_automation_env'])
    if tc['chrome']['automation_allowed']:
        g.note('FINDING: with TAURI_WEBVIEW_AUTOMATION=true a non-e2e build enables WebKit automation on the chrome (Tauri) context. '
               'No inspector listens without WEBKIT_INSPECTOR_SERVER (scrubbed), but the variable should join the startup scrub list '
               '(vb-security ENGINE_ENV_VARS) for non-e2e builds.')

    # 6. Negative control (labelled): the same hostile inspector variables WITHOUT the scrub.
    #    Shows the scrub is what keeps the inspector closed. Loopback-only, local probe page, quit at once.
    time.sleep(1.0)
    n_ins, n_http = free_port(), free_port()
    neg_env = {'WEBKIT_INSPECTOR_SERVER': f'127.0.0.1:{n_ins}', 'WEBKIT_INSPECTOR_HTTP_SERVER': f'127.0.0.1:{n_http}'}
    neg = s.launch(args=['--unsafe-no-env-scrub'], start_url=s.origin_a + '/probes/basic.html?negative-control=1', env=neg_env, name='negative-control')
    neg.wait_load(since=0, uri_part='negative-control')
    time.sleep(2.5)
    nsnap = snapshot(neg)
    npids = {neg.proc.pid} | {d['pid'] for d in nsnap[1]}
    nl = listeners_for(npids, [n_ins, n_http])
    nkids = {}
    for d in nsnap[1]:
        env = S.environ_of(d['pid'])
        if isinstance(env, list):
            nkids[f"{d['kind']}:{d['pid']}"] = sorted(k.split('=', 1)[0] for k in env if k.startswith('WEBKIT_'))
    http_resp = None
    try:
        import urllib.request
        with urllib.request.urlopen(f'http://127.0.0.1:{n_http}/', timeout=3) as r:
            http_resp = {'status': r.status, 'bytes': len(r.read())}
    except Exception as e:  # noqa: BLE001
        http_resp = f'error: {e}'
    neg.quit()
    g.data['negative_control_without_scrub'] = {'listeners': nl, 'child_env_webkit_vars': nkids, 'inspector_http_probe': http_resp,
                                                'requested_ports': [n_ins, n_http]}
    g.note(f'NEGATIVE CONTROL (--unsafe-no-env-scrub, not a product configuration): listeners={nl}; inspector HTTP probe={http_resp}; '
           'this run is evidence that the scrub matters, not part of the pass criterion.')
g.save()
