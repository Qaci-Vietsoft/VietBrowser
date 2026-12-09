<script lang="ts">
  let count = $state(2);
  let ok = $state(true);
</script>

<svelte:head><title>VietBrowser</title></svelte:head>
<button aria-label="Close tab" title="{count} items">×</button>
<input placeholder={'Search'} />
<img src="logo.png" alt={`Logo ${count}`} />
<p>Hello</p>
<p>{ok ? 'Yes' : 'No'}</p>
<p>{`${count} tabs`}</p>
<select><option label="First" value="first"></option></select>

<style>
  p {
    color: red;
  }
</style>
