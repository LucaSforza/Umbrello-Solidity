/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * SPDX-FileCopyrightText: 2026 Luca Sforza <lucasforza1234@icloud.com>
 * SPDX-FileCopyrightText: 2004-2022 Umbrello UML Modeller Authors
 * <umbrello-devel@kde.org>
 */

#ifndef SOLIDITYWRITER_H
#define SOLIDITYWRITER_H

#include "classifier.h"
#include "simplecodegenerator.h"

class QTextStream;

/**
 * SolidityWriter generates Solidity smart contracts based strictly on the
 * EthereumPSMtoSolidity MTL template specifications.
 */
class SolidityWriter : public SimpleCodeGenerator {
  Q_OBJECT
public:
  SolidityWriter();
  virtual ~SolidityWriter();

  virtual void writeClass(UMLClassifier *c);

  virtual Uml::ProgrammingLanguage::Enum language() const;
  virtual QStringList reservedKeywords() const;
  QStringList defaultDatatypes() const;

private:
  // Template-driven generation methods
  void writeAttributes(UMLClassifier *c, QTextStream &ts);
  void writeStructs(UMLClassifier *c, QTextStream &ts);
  void writeEnums(UMLClassifier *c, QTextStream &ts);
  void writeModifiers(UMLClassifier *c, QTextStream &ts);
  void writeOperations(UMLClassifier *c, QTextStream &ts);
  void writeAssociation(UMLClassifier *c, QTextStream &ts);
  void writeAggregations(UMLClassifier *c, QTextStream &ts);
  void writeInterface(UMLClassifier *c, QTextStream &ts);
  // Stub for the complex StateMachine to Functions conversion from MTL
  void writeStateMachines(UMLClassifier *c, QTextStream &ts);

  QString toSolidityVisibility(Uml::Visibility::Enum v) const;
};

#endif // SOLIDITYWRITER_H
