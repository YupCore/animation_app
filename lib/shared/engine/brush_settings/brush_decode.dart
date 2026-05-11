Map<Object?, Object?> asBrushMap(Object? value) {
  return value is Map ? value.cast<Object?, Object?>() : const {};
}

double? toDouble(Object? value) {
  if (value is num) {
    return value.toDouble();
  }
  if (value is String) {
    return double.tryParse(value);
  }
  return null;
}

bool? toBool(Object? value) {
  if (value is bool) {
    return value;
  }
  return null;
}

int? toInt(Object? value) {
  if (value is int) {
    return value;
  }
  if (value is num) {
    return value.toInt();
  }
  if (value is String) {
    return int.tryParse(value);
  }
  return null;
}
