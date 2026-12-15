<script lang="ts">
  import { onMount } from 'svelte';
  let scrollElement: HTMLDivElement;
  let cellSize = $state(12);
  onMount(() => {
    const fit = () => {
      // Equal, whole-pixel squares and 4px gutters avoid fractional grid tracks.
      cellSize = Math.max(
        8,
        Math.min(12, Math.floor((scrollElement.clientWidth - 40 - 52 * 4) / 53 / 4) * 4)
      );
    };
    const observer = new ResizeObserver(fit);
    observer.observe(scrollElement);
    fit();
    return () => observer.disconnect();
  });
  const months = [
    'Jan',
    'Feb',
    'Mar',
    'Apr',
    'May',
    'Jun',
    'Jul',
    'Aug',
    'Sep',
    'Oct',
    'Nov',
    'Dec'
  ];
  const weeks = Array.from({ length: 53 }, (_, index) => index);
  const days = Array.from({ length: 7 }, (_, index) => index);
  // Design preview only. Replace with review-history data once it is available.
  const activity: Record<string, number> = {
    '38-0': 1,
    '39-0': 3,
    '38-2': 2,
    '38-3': 4,
    '37-4': 1,
    '38-4': 1,
    '37-5': 3,
    '38-5': 2,
    '37-6': 2,
    '38-6': 3
  };
</script>

<figure
  style:--heat-cell-size="{cellSize}px"
  class="heatmap-panel"
  aria-label="Sample review activity for 2026"
>
  <div class="heatmap-scroll" bind:this={scrollElement}>
    <div class="heatmap-content">
      <div class="heatmap-months" aria-hidden="true">
        {#each months as month}<span>{month}</span>{/each}
      </div>
      <div class="heatmap-body" aria-hidden="true">
        <div class="day-labels"><span>Mon</span><span>Wed</span><span>Fri</span></div>
        <div class="heatmap-grid">
          {#each weeks as week}
            <div class="heatmap-week">
              {#each days as day}
                <span
                  class="heat-cell level-{activity[week + '-' + day] ?? 0}"
                  title="Sample activity"
                  class:outside={(week === 0 && day < 3) || (week === 52 && day > 3)}
                ></span>
              {/each}
            </div>
          {/each}
        </div>
      </div>
    </div>
  </div>
  <figcaption><span>2026</span><span class="sample-label">Sample activity</span></figcaption>
</figure>
