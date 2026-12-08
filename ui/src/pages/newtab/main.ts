// Entry point of the new-tab page (newtab.html, served as vietbrowser://newtab/).
import { startPage } from '../start';
import { NewTabModel } from './model.svelte';
import NewTabPage from './NewTabPage.svelte';

void startPage('newTab', (client) => new NewTabModel(client), NewTabPage);
