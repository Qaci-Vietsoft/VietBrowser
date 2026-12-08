<script lang="ts">
  // What the chrome draws over the active tab's content area: an interstitial, an error page or
  // a renderer failure page, and above it the tab's first pending script dialog or external
  // application prompt. In the real app these are drawn in an overlay view sized to the content
  // area (design D2); see docs/architecture/chrome-ui.md.
  import ErrorPage from './ErrorPage.svelte';
  import ExternalProtocolPrompt from './ExternalProtocolPrompt.svelte';
  import Interstitial from './Interstitial.svelte';
  import RendererFailure from './RendererFailure.svelte';
  import ScriptDialog from './ScriptDialog.svelte';
  import type { ChromeState } from '../state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let tab = $derived(chrome.active);
  let failure = $derived(
    tab && (tab.load === 'crashed' || (tab.load === 'unresponsive' && !tab.waiting)) ? tab.load : null,
  );
  let dialog = $derived(tab?.dialogs[0]);
  let prompt = $derived(tab?.prompts[0]);
</script>

{#if tab}
  {#if tab.interstitial}
    {#key tab.interstitial.interstitialId}
      <Interstitial
        interstitial={tab.interstitial}
        onrespond={(action) => tab.interstitial && chrome.respondInterstitial(tab.tabId, tab.interstitial.interstitialId, action)}
      />
    {/key}
  {:else if tab.error && tab.load === 'failed'}
    <ErrorPage error={tab.error} onretry={() => chrome.reload(false, tab.tabId)} />
  {:else if failure}
    <RendererFailure kind={failure} onreload={() => chrome.reload(false, tab.tabId)} onwait={() => (tab.waiting = true)} />
  {/if}
  {#if dialog || prompt}
    <div class="dialog-layer">
      {#if dialog}
        {#key dialog.dialogId}
          <ScriptDialog {dialog} onrespond={(accept, text) => chrome.respondDialog(tab.tabId, dialog.dialogId, accept, text)} />
        {/key}
      {:else if prompt}
        {#key prompt.promptId}
          <ExternalProtocolPrompt {prompt} onrespond={(allow) => chrome.respondExternal(tab.tabId, prompt.promptId, allow)} />
        {/key}
      {/if}
    </div>
  {/if}
{/if}
