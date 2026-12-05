import iconAdd from '@ktibow/iconset-material-symbols/add';
import iconArchive from '@ktibow/iconset-material-symbols/archive-outline';
import iconListAlt from '@ktibow/iconset-material-symbols/list-alt-outline';
import iconListAltFilled from '@ktibow/iconset-material-symbols/list-alt';
import iconArrowBack from '@ktibow/iconset-material-symbols/arrow-back';
import iconArrowDownward from '@ktibow/iconset-material-symbols/arrow-downward';
import iconArrowUpward from '@ktibow/iconset-material-symbols/arrow-upward';
import iconCalendarClock from '@ktibow/iconset-material-symbols/calendar-clock-outline';
import iconCardsStack from '@ktibow/iconset-material-symbols/cards-stack-outline';
import iconCardsStackFilled from '@ktibow/iconset-material-symbols/cards-stack';
import iconCheck from '@ktibow/iconset-material-symbols/check';
import iconCheckBox from '@ktibow/iconset-material-symbols/check-box';
import iconCheckBoxOutlineBlank from '@ktibow/iconset-material-symbols/check-box-outline-blank';
import iconChevronRight from '@ktibow/iconset-material-symbols/chevron-right';
import iconClose from '@ktibow/iconset-material-symbols/close';
import iconContentCopy from '@ktibow/iconset-material-symbols/content-copy-outline';
import iconDarkMode from '@ktibow/iconset-material-symbols/dark-mode-outline';
import iconDatabaseSearch from '@ktibow/iconset-material-symbols/database-search-outline';
import iconDatabaseSearchFilled from '@ktibow/iconset-material-symbols/database-search';
import iconDelete from '@ktibow/iconset-material-symbols/delete-outline';
import iconDragIndicator from '@ktibow/iconset-material-symbols/drag-indicator';
import iconDownload from '@ktibow/iconset-material-symbols/download';
import iconEdit from '@ktibow/iconset-material-symbols/edit-outline';
import iconExpandMore from '@ktibow/iconset-material-symbols/expand-more';
import iconFiberNew from '@ktibow/iconset-material-symbols/fiber-new';
import iconFileExport from '@ktibow/iconset-material-symbols/file-export-outline';
import iconFilterList from '@ktibow/iconset-material-symbols/filter-list';
import iconHelp from '@ktibow/iconset-material-symbols/help-outline';
import iconHelpFilled from '@ktibow/iconset-material-symbols/help';
import iconHistory from '@ktibow/iconset-material-symbols/history';
import iconInfo from '@ktibow/iconset-material-symbols/info-outline';
import iconLabel from '@ktibow/iconset-material-symbols/label-outline';
import iconLabelOff from '@ktibow/iconset-material-symbols/label-off-outline';
import iconLightMode from '@ktibow/iconset-material-symbols/light-mode-outline';
import iconManageSearch from '@ktibow/iconset-material-symbols/manage-search';
import iconMoreVert from '@ktibow/iconset-material-symbols/more-vert';
import iconPauseCircle from '@ktibow/iconset-material-symbols/pause-circle-outline';
import iconRefresh from '@ktibow/iconset-material-symbols/refresh';
import iconSave from '@ktibow/iconset-material-symbols/save-outline';
import iconSchool from '@ktibow/iconset-material-symbols/school-outline';
import iconSearch from '@ktibow/iconset-material-symbols/search';
import iconSettings from '@ktibow/iconset-material-symbols/settings-outline';
import iconSettingsFilled from '@ktibow/iconset-material-symbols/settings';
import iconSwapVert from '@ktibow/iconset-material-symbols/swap-vert';
import iconTextFieldsAlt from '@ktibow/iconset-material-symbols/text-fields-alt';
import iconViewColumn from '@ktibow/iconset-material-symbols/view-column-outline';
import iconVisibility from '@ktibow/iconset-material-symbols/visibility-outline';

const icons: Record<string, typeof iconAdd> = {
  add: iconAdd,
  archive: iconArchive,
  list_alt: iconListAlt,
  arrow_back: iconArrowBack,
  arrow_downward: iconArrowDownward,
  arrow_upward: iconArrowUpward,
  calendar_clock: iconCalendarClock,
  cards_stack: iconCardsStack,
  check: iconCheck,
  check_box: iconCheckBox,
  check_box_outline_blank: iconCheckBoxOutlineBlank,
  chevron_right: iconChevronRight,
  close: iconClose,
  content_copy: iconContentCopy,
  dark_mode: iconDarkMode,
  database_search: iconDatabaseSearch,
  delete: iconDelete,
  download: iconDownload,
  drag_indicator: iconDragIndicator,
  edit: iconEdit,
  expand_more: iconExpandMore,
  fiber_new: iconFiberNew,
  file_export: iconFileExport,
  filter_list: iconFilterList,
  help: iconHelp,
  history: iconHistory,
  info: iconInfo,
  label: iconLabel,
  label_off: iconLabelOff,
  light_mode: iconLightMode,
  manage_search: iconManageSearch,
  more_vert: iconMoreVert,
  pause_circle: iconPauseCircle,
  refresh: iconRefresh,
  save: iconSave,
  school: iconSchool,
  search: iconSearch,
  settings: iconSettings,
  swap_vert: iconSwapVert,
  text_fields_alt: iconTextFieldsAlt,
  view_column: iconViewColumn,
  visibility: iconVisibility,
};

const filledIcons: Record<string, typeof iconAdd> = {
  cards_stack: iconCardsStackFilled,
  database_search: iconDatabaseSearchFilled,
  help: iconHelpFilled,
  list_alt: iconListAltFilled,
  settings: iconSettingsFilled,
};

export function materialIcon(name: string, filled = false) {
  return (filled ? filledIcons[name] : undefined) ?? icons[name] ?? iconHelp;
}
