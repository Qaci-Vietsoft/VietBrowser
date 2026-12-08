// Entry point of the history page (history.html, served as vietbrowser://history/).
import { startPage } from '../start';
import HistoryPage from './HistoryPage.svelte';
import { HistoryModel } from './model.svelte';

void startPage('history', (client) => new HistoryModel(client), HistoryPage);
