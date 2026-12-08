<script lang="ts">
  // SEEDED DEFECT (mock build, `?fixture=unlabeled-control` only): an icon-only button without an
  // accessible name. The accessibility check must report it (accessibility: automated
  // accessibility checks, "missing label fails build"); e2e/a11y.spec.ts asserts that it does.
  import Icon from '../ui/Icon.svelte';
</script>

<div class="seeded-defect" data-testid="seeded-unlabeled-control">
  <!-- The missing label is the point of this fixture. -->
  <button type="button" class="vb-icon-button" data-testid="unlabeled-button"><Icon name="menu" /></button>
</div>

<style>
  .seeded-defect {
    position: fixed;
    right: 0.5rem;
    bottom: 0.5rem;
    z-index: 50;
  }
</style>
