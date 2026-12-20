import QtQuick

// A weight in kg: up to 999, with one decimal after a comma or a point
// ("62,5"). Store.kgValue() reads it, Store.kgText() writes it.
RegularExpressionValidator {
    regularExpression: /^\d{0,3}([.,]\d?)?$/
}
