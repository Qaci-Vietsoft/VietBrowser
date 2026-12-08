"""Minimum WebKitGTK version implied by the WebKitGTK API the spike uses (from the GObject
introspection data: each function, signal and property carries a `version` attribute)."""
import json
import re
import sys
import xml.etree.ElementTree as ET

import spikelib as S

GIR = '/usr/share/gir-1.0/WebKit2-4.1.gir'
NS = {'c': 'http://www.gtk.org/introspection/c/1.0', 'g': 'http://www.gtk.org/introspection/core/1.0',
      'glib': 'http://www.gtk.org/introspection/glib/1.0'}

# (C identifier, signal "Class::signal" or property "Class:prop", role)
# role: essential = needed by the adapter design; test = e2e/test channel only; diagnostic = evidence only.
USED = [
    ('webkit_web_context_new_with_website_data_manager', 'essential'),
    ('webkit_website_data_manager_new', 'essential'),
    ('webkit_website_data_manager_set_tls_errors_policy', 'essential'),
    ('webkit_website_data_manager_fetch', 'essential'),
    ('webkit_website_data_manager_get_cookie_manager', 'essential'),
    ('webkit_cookie_manager_set_persistent_storage', 'essential'),
    ('webkit_web_context_set_sandbox_enabled', 'essential'),
    ('webkit_web_context_set_automation_allowed', 'essential'),
    ('webkit_web_context_set_preferred_languages', 'essential'),
    ('webkit_web_context_register_uri_scheme', 'essential'),
    ('webkit_web_context_allow_tls_certificate_for_host', 'essential'),
    ('webkit_web_view_new_with_related_view', 'essential'),
    ('webkit_web_view_get_tls_info', 'essential'),
    ('webkit_web_view_terminate_web_process', 'essential'),
    ('webkit_web_view_get_is_web_process_responsive', 'essential'),
    ('webkit_web_view_try_close', 'essential'),
    ('webkit_web_view_load_uri', 'essential'),
    ('webkit_web_view_reload', 'essential'),
    ('webkit_web_view_get_user_content_manager', 'essential'),
    ('webkit_user_content_manager_new', 'essential'),
    ('webkit_user_content_manager_register_script_message_handler', 'essential'),
    ('webkit_script_dialog_ref', 'essential'),
    ('webkit_script_dialog_close', 'essential'),
    ('webkit_script_dialog_confirm_set_confirmed', 'essential'),
    ('webkit_script_dialog_prompt_set_text', 'essential'),
    ('webkit_navigation_policy_decision_get_navigation_action', 'essential'),
    ('webkit_navigation_action_is_user_gesture', 'essential'),
    ('webkit_navigation_action_is_redirect', 'essential'),
    ('webkit_response_policy_decision_is_mime_type_supported', 'essential'),
    ('webkit_response_policy_decision_is_main_frame_main_resource', 'essential'),
    ('webkit_policy_decision_download', 'essential'),
    ('webkit_download_set_destination', 'essential'),
    ('webkit_permission_request_deny', 'essential'),
    ('webkit_user_media_permission_is_for_audio_device', 'essential'),
    ('webkit_user_media_permission_is_for_video_device', 'essential'),
    ('webkit_user_media_permission_is_for_display_device', 'essential'),
    ('webkit_media_key_system_permission_get_name', 'diagnostic'),
    ('webkit_settings_set_enable_media_stream', 'essential'),
    ('webkit_settings_set_enable_developer_extras', 'essential'),
    ('webkit_settings_set_enable_write_console_messages_to_stdout', 'essential'),
    ('webkit_settings_set_allow_file_access_from_file_urls', 'essential'),
    ('webkit_settings_set_allow_universal_access_from_file_urls', 'essential'),
    ('webkit_settings_set_javascript_can_open_windows_automatically', 'essential'),
    ('webkit_settings_set_enable_back_forward_navigation_gestures', 'essential'),
    ('webkit_settings_set_enable_fullscreen', 'essential'),
    ('webkit_settings_set_enable_mock_capture_devices', 'test'),
    ('webkit_web_view_call_async_javascript_function', 'test'),
    ('webkit_navigation_action_get_frame_name', 'diagnostic'),
    ('webkit_web_context_get_sandbox_enabled', 'diagnostic'),
    ('webkit_website_data_manager_get_itp_enabled', 'diagnostic'),
    ('webkit_settings_get_all_features', 'diagnostic'),
    ('webkit_settings_get_feature_enabled', 'diagnostic'),
    ('webkit_settings_set_feature_enabled', 'candidate'),
    ('webkit_web_view_get_page_id', 'diagnostic'),
    ('webkit_web_view_is_controlled_by_automation', 'diagnostic'),
    ('webkit_get_major_version', 'diagnostic'),
    ('webkit_permission_state_query_finish', 'candidate'),
    ('WebView::load-failed-with-tls-errors', 'essential'),
    ('WebView::permission-request', 'essential'),
    ('WebView::script-dialog', 'essential'),
    ('WebView::decide-policy', 'essential'),
    ('WebView::create', 'essential'),
    ('WebView::ready-to-show', 'essential'),
    ('WebView::close', 'essential'),
    ('WebView::web-process-terminated', 'essential'),
    ('WebView::enter-fullscreen', 'essential'),
    ('WebView::leave-fullscreen', 'essential'),
    ('WebView::resource-load-started', 'essential'),
    ('WebView::load-changed', 'essential'),
    ('WebView::query-permission-state', 'candidate'),
    ('WebView::insecure-content-detected', 'deprecated-not-emitted'),
    ('WebContext::download-started', 'essential'),
    ('WebContext::automation-started', 'diagnostic'),
    ('Download::decide-destination', 'essential'),
    ('UserContentManager::script-message-received', 'essential'),
]


def main():
    root = ET.parse(GIR).getroot()
    fn = {}
    for el in root.iter():
        cid = el.get('{%s}identifier' % NS['c'])
        if cid:
            fn[cid] = (el.get('version'), el.get('deprecated-version'))
    sig = {}
    for cls in root.iter('{%s}class' % NS['g']):
        for s in cls.findall('{%s}signal' % NS['glib']):
            sig[f"{cls.get('name')}::{s.get('name')}"] = (s.get('version'), s.get('deprecated-version'))
    rows = []
    for name, role in USED:
        v = sig.get(name) if '::' in name else fn.get(name)
        rows.append({'api': name, 'role': role, 'since': v[0] if v else 'not found', 'deprecated': v[1] if v else None})

    def key(v):
        return tuple(int(x) for x in re.findall(r'\d+', v)) if v and v[0].isdigit() else (0,)
    out = {}
    for role in ('essential', 'test', 'diagnostic', 'candidate'):
        rs = [r for r in rows if r['role'] == role and r['since'] not in (None, 'not found')]
        top = max(rs, key=lambda r: key(r['since'])) if rs else None
        out[role] = {'max_since': top and top['since'], 'apis_at_max': [r['api'] for r in rs if top and r['since'] == top['since']]}
    unversioned = [r['api'] for r in rows if r['since'] is None]
    result = {'gir': GIR, 'rows': rows, 'by_role': out, 'no_version_attribute (present since the 4.x API start)': unversioned}
    S.write_evidence('api', 'webkitgtk-api-versions.json', result)
    print(json.dumps(out, indent=1))
    print('not found:', [r['api'] for r in rows if r['since'] == 'not found'])


if __name__ == '__main__':
    sys.exit(main())
