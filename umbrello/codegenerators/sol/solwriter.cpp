/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * SPDX-FileCopyrightText: 2026 Luca Sforza <lucasforza1234@icloud.com>
 * SPDX-FileCopyrightText: 2004-2022 Umbrello UML Modeller Authors
 * <umbrello-devel@kde.org>
 */

#include "solwriter.h"

#include "association.h"
#include "attribute.h"
#include "debug_utils.h"
#include "enum.h"
#include "enumliteral.h"
#include "operation.h"
#include "umlrole.h"

#include <QFile>
#include <QTextStream>
#include <qstringliteral.h>

SolidityWriter::SolidityWriter() {}
SolidityWriter::~SolidityWriter() {}

QString SolidityWriter::toSolidityVisibility(Uml::Visibility::Enum v) const {
  switch (v) {
  case Uml::Visibility::Public:
    return QStringLiteral("public");
  case Uml::Visibility::Protected:
    return QStringLiteral("internal");
  case Uml::Visibility::Private:
    return QStringLiteral("private");
  default:
    return QStringLiteral(""); // Defaults handled per context
  }
}

void SolidityWriter::writeClass(UMLClassifier *c) {
  if (!c)
    return;

  // Skip standalone enums/structs if they are meant to be nested
  // However, if it's the main contract class:
  QString className = cleanName(c->name());
  if (className.isEmpty()) {
    qWarning()
        << "SolidityWriter::writeClass: Classifier has empty name, skipping";
    return;
  }
  QString fileName = className + QStringLiteral(".sol");

  QFile fileSol;
  if (!openFile(fileSol, fileName)) {
    Q_EMIT codeGenerated(c, false);
    return;
  }
  QTextStream ts(&fileSol);

  // 1. Headers exactly as specified in the MTL
  ts << "// SPDX-License-Identifier: GNU" << m_endl;
  ts << "pragma solidity 0.8.34;" << m_endl;

  // 2. Contract Declaration
  QString inheritanceStr = QStringLiteral("");
  UMLClassifierList superclasses = c->getSuperClasses();
  if (!superclasses.isEmpty()) {
    inheritanceStr =
        QStringLiteral(" is ") + cleanName(superclasses.first()->name());
  }
  std::string def = "";
  if (c->isInterface()) {
    def = "interface ";
  } else {
    def = "contract ";
  }
  ts << def.c_str() << className << inheritanceStr << " {" << m_endl;

  // 3. Sequential body generation following MTL order
  writeAttributes(c, ts);
  writeStructs(c, ts);
  writeEnums(c, ts);
  writeModifiers(c, ts);
  writeAssociation(c, ts);
  writeOperations(c, ts);
  writeStateMachines(c, ts);

  ts << "}" << m_endl; // End contract/interface

  ts.flush();
  fileSol.flush();
  fileSol.close();
  Q_EMIT codeGenerated(c, true);
  Q_EMIT showGeneratedFile(fileSol.fileName());
}

void SolidityWriter::writeAttributes(UMLClassifier *c, QTextStream &ts) {
  UMLAttributeList atl = c->getAttributeList();
  for (UMLAttribute *at : atl) {
    QString type = cleanName(at->getTypeName());
    QString vis = toSolidityVisibility(at->visibility());
    QString name = cleanName(at->name());

    ts << m_indentation << type << " " << vis << " " << name;

    if (!at->getInitialValue().isEmpty()) {
      ts << " = " << at->getInitialValue();
    }
    ts << ";" << m_endl;
  }
}

void SolidityWriter::writeStructs(UMLClassifier *c, QTextStream &ts) {
  // MTL logic: [for (cn : Class | c.ownedElement->filter(Class))] struct
  // [cn.name/]{ [for (p : Property | cn.attribute)] ... } [/for]
  UMLObjectList elements = c->containedObjects();
  for (UMLObject *obj : elements) {
    if (obj->baseType() == UMLObject::ot_Class) {
      UMLClassifier *inner = static_cast<UMLClassifier *>(obj);
      // Treat inner classes stereotyped as 'struct' to map directly to Solidity
      // structs
      if (inner->stereotype().toLower() == QStringLiteral("struct") ||
          inner->isAbstract()) {
        ts << m_indentation << "struct " << cleanName(inner->name()) << " {"
           << m_endl;
        for (UMLAttribute *at : inner->getAttributeList()) {
          QString type = cleanName(at->getTypeName());
          if (type.isEmpty())
            type = QStringLiteral("uint256"); // Solidity fallback
          ts << m_indentation << m_indentation << type << " "
             << cleanName(at->name()) << ";" << m_endl;
        }
        ts << m_indentation << "}" << m_endl;
      }
    }
  }
}

void SolidityWriter::writeAssociation(UMLClassifier *c, QTextStream &ts) {
  // Associations represent contract references or arrays of addresses in
  // Solidity
  UMLAssociationList assocList = c->getAssociations();

  int i = 0;
  for (UMLAssociation *a : assocList) {
    i++;
    Uml::RoleType::Enum role =
        (a->getObject(Uml::RoleType::A)->name() == c->name()
             ? Uml::RoleType::B
             : Uml::RoleType::A);
    QString roleName = cleanName(a->getRoleName(role));
    if (roleName.isEmpty()) {
      roleName = QStringLiteral("assoc") + QString::number(i);
    }

    // Multiplicity check for mapping to arrays [cite: 164]
    bool okCvt;
    int nMulti = a->getMultiplicity(role).toInt(&okCvt, 10);
    bool isCollection =
        !a->getMultiplicity(role).isEmpty() && (!okCvt || nMulti > 1);
    QString typeName = cleanName(a->getObject(role)->name());

    if (isCollection) {
      ts << m_indentation << "mapping( " << typeName << "=> bool)"
         << " public " << roleName << ";" << m_endl;
    } else {
      ts << m_indentation << typeName << " public " << roleName << ";"
         << m_endl;
    }
  }
}

void SolidityWriter::writeAggregations(UMLClassifier *c, QTextStream &ts) {
  // Associations represent contract references or arrays of addresses in
  // Solidity
  UMLAssociationList assocList = c->getAggregations();
  assocList.append(c->getCompositions());

  int i = 0;
  for (UMLAssociation *a : assocList) {
    i++;
    Uml::RoleType::Enum role =
        (a->getObject(Uml::RoleType::A)->name() == c->name()
             ? Uml::RoleType::B
             : Uml::RoleType::A);
    if (role != Uml::RoleType::A) {
      continue;
    }
    QString roleName = cleanName(a->getRoleName(role));
    if (roleName.isEmpty()) {
      roleName = QStringLiteral("assoc") + QString::number(i);
    }

    bool okCvt;
    int nMulti = a->getMultiplicity(role).toInt(&okCvt, 10);
    bool isCollection =
        !a->getMultiplicity(role).isEmpty() && (!okCvt || nMulti > 1);
    QString typeName = cleanName(a->getObject(role)->name());

    if (isCollection) {
      ts << m_indentation << "mapping( " << typeName << "=> bool)"
         << " public " << roleName << ";" << m_endl;
    } else {
      ts << m_indentation << typeName << " public " << roleName << ";"
         << m_endl;
    }
  }
}

void SolidityWriter::writeEnums(UMLClassifier *c, QTextStream &ts) {
  UMLObjectList elements = c->containedObjects();
  for (UMLObject *obj : elements) {
    if (obj->baseType() == UMLObject::ot_Enum) {
      UMLEnum *en = static_cast<UMLEnum *>(obj);
      ts << m_indentation << "enum " << cleanName(en->name()) << " {" << m_endl;

      UMLClassifierListItemList literals =
          en->getFilteredList(UMLObject::ot_EnumLiteral);
      QStringList literalNames;
      for (UMLClassifierListItem *litObj : literals) {
        literalNames << cleanName(litObj->name());
      }

      // FIX: Separate the QStringLiteral from the dynamic concatenation
      QString separator = QStringLiteral(",\n") + m_indentation + m_indentation;
      ts << m_indentation << m_indentation << literalNames.join(separator)
         << m_endl;
      ts << m_indentation << "}" << m_endl;
    }
  }
}
void SolidityWriter::writeModifiers(UMLClassifier *c, QTextStream &ts) {
  // MTL logic: [for (m : Constraint | c.ownedElement->filter(Constraint))]
  // modifier [m.name/](){ [m.specification/] } [/for] In standard Umbrello
  // usage, modifiers are frequently modeled as operations with the <<modifier>>
  // stereotype
  UMLOperationList ops = c->getOpList();
  for (UMLOperation *op : ops) {
    if (op->stereotype().toLower() == QStringLiteral("modifier") ||
        op->stereotype().toLower() == QStringLiteral("constraint")) {
      ts << m_indentation << "modifier " << cleanName(op->name()) << "() {"
         << m_endl;

      QString spec = op->getSourceCode();
      if (!spec.isEmpty()) {
        ts << formatSourceCode(spec, m_indentation + m_indentation);
      } else {
        // Essential default logic for Solidity modifiers
        ts << m_indentation << m_indentation << "_;" << m_endl;
      }

      ts << m_indentation << "}" << m_endl;
    }
  }
}

void SolidityWriter::writeOperations(UMLClassifier *c, QTextStream &ts) {
  UMLOperationList ops(c->getOpList());
  for (UMLOperation *op : ops) {
    QString stereotype = op->stereotype().toLower();

    // Exclude modifiers since they are handled independently in writeModifiers
    if (stereotype == QStringLiteral("modifier") ||
        stereotype == QStringLiteral("constraint"))
      continue;

    QString name = cleanName(op->name());
    QString vis = toSolidityVisibility(op->visibility());

    QStringList paramStrs;
    UMLAttribute *returnParam = nullptr;

    UMLAttributeList atl = op->getParmList();
    for (UMLAttribute *at : atl) {
      if (at->name() == QStringLiteral("return") ||
          cleanName(op->getTypeName()) == cleanName(at->getTypeName())) {
        returnParam = at;
        continue;
      }
      paramStrs << cleanName(at->getTypeName()) + QStringLiteral(" ") +
                       cleanName(at->name());
    }

    if (stereotype == QStringLiteral("event")) {
      ts << m_indentation << "event " << name << " ("
         << paramStrs.join(QStringLiteral(", ")) << ");" << m_endl;
    } else if (stereotype == QStringLiteral("constructor")) {
      ts << m_indentation << "constructor ("
         << paramStrs.join(QStringLiteral(", ")) << ") " << vis << " {"
         << m_endl;
      ts << formatSourceCode(op->getSourceCode(),
                             m_indentation + m_indentation);
      ts << m_indentation << "}" << m_endl;
    } else {
      ts << m_indentation << "function " << name << " ("
         << paramStrs.join(QStringLiteral(", ")) << ") " << vis;

      QString returnType = cleanName(op->getTypeName());
      if (!returnType.isEmpty() && returnType != QStringLiteral("void")) {
        ts << " returns (" << returnType << ")";
      }

      ts << " {" << m_endl;
      ts << formatSourceCode(op->getSourceCode(),
                             m_indentation + m_indentation);
      ts << m_indentation << "}" << m_endl;
    }
  }
}

void SolidityWriter::writeStateMachines(UMLClassifier *c, QTextStream &ts) {
  // FIX: Instead of relying on a missing ot_StateMachine enum, we scan
  // the class's operations directly for state machine transition stereotypes.
  bool hasStateMachine = false;

  UMLOperationList smOps = c->getOpList();
  for (UMLOperation *op : smOps) {
    if (op->stereotype().toLower() == QStringLiteral("transition")) {
      // Only write the state tracking variable if we actually find transitions
      if (!hasStateMachine) {
        ts << m_indentation << "// State Machine Implementation" << m_endl;
        ts << m_indentation << "string public state = \"Init\";" << m_endl;
        hasStateMachine = true;
      }

      ts << m_indentation << "function " << cleanName(op->name())
         << "() internal {" << m_endl;
      ts << formatSourceCode(op->getSourceCode(),
                             m_indentation + m_indentation);
      ts << m_indentation << "}" << m_endl;
    }
  }
}

Uml::ProgrammingLanguage::Enum SolidityWriter::language() const {
  return Uml::ProgrammingLanguage::Reserved;
}

QStringList SolidityWriter::reservedKeywords() const {
  static QStringList keywords;
  if (keywords.isEmpty()) {
    keywords << QStringLiteral("contract") << QStringLiteral("function")
             << QStringLiteral("event") << QStringLiteral("modifier")
             << QStringLiteral("struct") << QStringLiteral("enum")
             << QStringLiteral("public") << QStringLiteral("private")
             << QStringLiteral("internal") << QStringLiteral("returns")
             << QStringLiteral("require") << QStringLiteral("constructor");
  }
  return keywords;
}

QStringList SolidityWriter::defaultDatatypes() const {
  QStringList l;
  l << QStringLiteral("uint256") << QStringLiteral("int256")
    << QStringLiteral("bool") << QStringLiteral("address")
    << QStringLiteral("string") << QStringLiteral("bytes32");
  return l;
}
