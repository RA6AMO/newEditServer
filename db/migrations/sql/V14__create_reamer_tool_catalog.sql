CREATE TABLE IF NOT EXISTS public.reamer_tool_catalog (
    id BIGSERIAL PRIMARY KEY,
    global_id BIGINT NOT NULL,
    name TEXT NULL,
    cutting_materials TEXT NULL,

    child_type_id BIGINT NULL,
    reamer_type TEXT NOT NULL,
    brand_id BIGINT NULL,
    shank_type_id BIGINT NULL,
    mounting_type TEXT NULL,
    coolant_through BOOLEAN NULL,

    shank_diameter_mm NUMERIC(10, 3) NULL,
    overall_length_mm NUMERIC(10, 3) NULL,
    cutting_diameter_mm NUMERIC(10, 3) NULL,
    flute_length_mm NUMERIC(10, 3) NULL,

    reamer_profile TEXT NULL,
    lead_length_mm NUMERIC(10, 3) NULL,
    tooth_count INTEGER NULL,
    reaming_allowance_mm NUMERIC(10, 3) NULL,
    reamer_tolerance TEXT NULL,
    flute_type TEXT NULL,

    qty_on_stock INTEGER NULL,
    qty_in_use INTEGER NULL,
    notes TEXT NULL,

    image_main BIGINT NULL,
    tool_material TEXT NULL,
    rotation_direction TEXT NULL,

    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    CONSTRAINT reamer_tool_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT reamer_tool_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT reamer_tool_catalog_tooth_count_positive_chk
      CHECK (tooth_count IS NULL OR tooth_count > 0),
    CONSTRAINT reamer_tool_catalog_shank_diameter_positive_chk
      CHECK (shank_diameter_mm IS NULL OR shank_diameter_mm > 0),
    CONSTRAINT reamer_tool_catalog_overall_length_positive_chk
      CHECK (overall_length_mm IS NULL OR overall_length_mm > 0),
    CONSTRAINT reamer_tool_catalog_cutting_diameter_positive_chk
      CHECK (cutting_diameter_mm IS NULL OR cutting_diameter_mm > 0),
    CONSTRAINT reamer_tool_catalog_flute_length_positive_chk
      CHECK (flute_length_mm IS NULL OR flute_length_mm > 0),
    CONSTRAINT reamer_tool_catalog_lead_length_positive_chk
      CHECK (lead_length_mm IS NULL OR lead_length_mm > 0),
    CONSTRAINT reamer_tool_catalog_reaming_allowance_positive_chk
      CHECK (reaming_allowance_mm IS NULL OR reaming_allowance_mm > 0),
    CONSTRAINT reamer_tool_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT reamer_tool_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT reamer_tool_catalog_reamer_type_chk
      CHECK (
        reamer_type IN (
          'machine_reamer',
          'Machine Reamers', 'machine reamers',
          'Machine Reamer', 'machine reamer',
          'Машинные', 'машинные', 'Машинная', 'машинная',
          'hand_reamer',
          'Hand Reamers', 'hand reamers',
          'Hand Reamer', 'hand reamer',
          'Ручные', 'ручные', 'Ручная', 'ручная'
        )
      ),
    CONSTRAINT reamer_tool_catalog_reamer_profile_chk
      CHECK (reamer_profile IS NULL OR reamer_profile IN ('straight', 'taper')),
    CONSTRAINT reamer_tool_catalog_flute_type_chk
      CHECK (flute_type IS NULL OR flute_type IN ('straight', 'spiral')),
    CONSTRAINT reamer_tool_catalog_mounting_type_chk
      CHECK (mounting_type IS NULL OR mounting_type IN ('shank', 'arbor', 'shell_mill_arbor', 'modular')),
    CONSTRAINT reamer_tool_catalog_rotation_direction_chk
      CHECK (rotation_direction IS NULL OR rotation_direction IN ('right', 'left', 'neutral'))
);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_name
    ON public.reamer_tool_catalog (name);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_cutting_materials
    ON public.reamer_tool_catalog (cutting_materials);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_name_fts
    ON public.reamer_tool_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_child_type_id
    ON public.reamer_tool_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_brand_id
    ON public.reamer_tool_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_reamer_type
    ON public.reamer_tool_catalog (reamer_type);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_mounting_type
    ON public.reamer_tool_catalog (mounting_type);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_catalog_soft_delete
    ON public.reamer_tool_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_reamer_tool_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.reamer_tool_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('reamer_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'reamer_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'reamer_tool'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_reamer_tool_catalog_to_registry ON public.reamer_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_reamer_tool_catalog_to_registry_insert ON public.reamer_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_reamer_tool_catalog_to_registry_delete ON public.reamer_tool_catalog;

CREATE TRIGGER trg_sync_reamer_tool_catalog_to_registry_insert
BEFORE INSERT ON public.reamer_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_reamer_tool_catalog_to_registry();

CREATE TRIGGER trg_sync_reamer_tool_catalog_to_registry_delete
AFTER DELETE ON public.reamer_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_reamer_tool_catalog_to_registry();

CREATE TABLE IF NOT EXISTS public.reamer_tool_images (
    id BIGSERIAL PRIMARY KEY,

    tool_id BIGINT NOT NULL REFERENCES public.reamer_tool_catalog(id) ON DELETE RESTRICT,
    slot TEXT NOT NULL,

    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,

    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT reamer_tool_images_slot_allowed_chk
      CHECK (slot IN ('image_main'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_reamer_tool_images_tool_slot_active
    ON public.reamer_tool_images (tool_id, slot)
    WHERE is_deleted = false;

ALTER TABLE public.reamer_tool_catalog
  DROP CONSTRAINT IF EXISTS reamer_tool_catalog_image_main_fk;

ALTER TABLE public.reamer_tool_catalog
  ADD CONSTRAINT reamer_tool_catalog_image_main_fk
  FOREIGN KEY (image_main)
  REFERENCES public.reamer_tool_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_reamer_tool_images_tool_id
    ON public.reamer_tool_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_images_tool_id_slot
    ON public.reamer_tool_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_reamer_tool_images_soft_delete
    ON public.reamer_tool_images (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_reamer_tool_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.reamer_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.reamer_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.reamer_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.reamer_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_reamer_tool_images_to_catalog ON public.reamer_tool_images;

CREATE TRIGGER trg_sync_reamer_tool_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.reamer_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_reamer_tool_images_to_catalog();

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_reamer_tool_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.reamer_tool_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore reamer_tool_images: parent reamer_tool_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_reamer_tool_images ON public.reamer_tool_images;

CREATE TRIGGER trg_prevent_restore_reamer_tool_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.reamer_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_reamer_tool_images();

CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_reamer_tool_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.reamer_tool_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.reamer_tool_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_reamer_tool_catalog ON public.reamer_tool_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_reamer_tool_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.reamer_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_reamer_tool_catalog();

DROP TRIGGER IF EXISTS trg_refresh_oib_owner_from_rtool
  ON public.reamer_tool_catalog;

CREATE TRIGGER trg_refresh_oib_owner_from_rtool
AFTER UPDATE OF name ON public.reamer_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.refresh_oib_owner_fields_from_catalog('reamer_tool');

DROP TRIGGER IF EXISTS trg_cascade_oib_from_rtool
  ON public.reamer_tool_catalog;

CREATE TRIGGER trg_cascade_oib_from_rtool
AFTER UPDATE OF is_deleted, deleted_at ON public.reamer_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_owner_to_oib();
