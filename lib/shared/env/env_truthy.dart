/// Returns true when [value] is one of the standard truthy spellings used
/// across the editor's env-var flags: `1`, `true`, `yes`, `on` (case
/// insensitive). Empty and null values are false.
bool envTruthy(String? value) {
  if (value == null || value.isEmpty) {
    return false;
  }
  switch (value.toLowerCase()) {
    case '1':
    case 'true':
    case 'yes':
    case 'on':
      return true;
    default:
      return false;
  }
}
