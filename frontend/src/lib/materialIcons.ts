import iconAdd from '@ktibow/iconset-material-symbols/add';
import iconArchive from '@ktibow/iconset-material-symbols/archive-outline';
import iconArrowBack from '@ktibow/iconset-material-symbols/arrow-back';
import iconArrowDownward from '@ktibow/iconset-material-symbols/arrow-downward';
import iconArrowUpward from '@ktibow/iconset-material-symbols/arrow-upward';
import iconCardsStack from '@ktibow/iconset-material-symbols/cards-stack-outline';
import iconCheck from '@ktibow/iconset-material-symbols/check';
import iconChevronRight from '@ktibow/iconset-material-symbols/chevron-right';
import iconClose from '@ktibow/iconset-material-symbols/close';
import iconDarkMode from '@ktibow/iconset-material-symbols/dark-mode-outline';
import iconDatabaseSearch from '@ktibow/iconset-material-symbols/database-search-outline';
import iconDelete from '@ktibow/iconset-material-symbols/delete-outline';
import iconDownload from '@ktibow/iconset-material-symbols/download';
import iconEdit from '@ktibow/iconset-material-symbols/edit-outline';
import iconExpandMore from '@ktibow/iconset-material-symbols/expand-more';
import iconHelp from '@ktibow/iconset-material-symbols/help-outline';
import iconHistory from '@ktibow/iconset-material-symbols/history';
import iconInfo from '@ktibow/iconset-material-symbols/info-outline';
import iconLibraryBooks from '@ktibow/iconset-material-symbols/library-books-outline';
import iconLightMode from '@ktibow/iconset-material-symbols/light-mode-outline';
import iconManageSearch from '@ktibow/iconset-material-symbols/manage-search';
import iconMoreVert from '@ktibow/iconset-material-symbols/more-vert';
import iconPauseCircle from '@ktibow/iconset-material-symbols/pause-circle-outline';
import iconRefresh from '@ktibow/iconset-material-symbols/refresh';
import iconSave from '@ktibow/iconset-material-symbols/save-outline';
import iconSearch from '@ktibow/iconset-material-symbols/search';
import iconSell from '@ktibow/iconset-material-symbols/sell-outline';
import iconSettings from '@ktibow/iconset-material-symbols/settings-outline';
import iconVisibility from '@ktibow/iconset-material-symbols/visibility-outline';

const icons: Record<string, typeof iconAdd> = {
  add: iconAdd,
  archive: iconArchive,
  arrow_back: iconArrowBack,
  arrow_downward: iconArrowDownward,
  arrow_upward: iconArrowUpward,
  cards_stack: iconCardsStack,
  check: iconCheck,
  chevron_right: iconChevronRight,
  close: iconClose,
  dark_mode: iconDarkMode,
  database_search: iconDatabaseSearch,
  delete: iconDelete,
  download: iconDownload,
  edit: iconEdit,
  expand_more: iconExpandMore,
  help: iconHelp,
  history: iconHistory,
  info: iconInfo,
  library_books: iconLibraryBooks,
  light_mode: iconLightMode,
  manage_search: iconManageSearch,
  more_vert: iconMoreVert,
  pause_circle: iconPauseCircle,
  refresh: iconRefresh,
  save: iconSave,
  search: iconSearch,
  sell: iconSell,
  settings: iconSettings,
  visibility: iconVisibility,
};

export function materialIcon(name: string) {
  return icons[name] ?? iconHelp;
}
